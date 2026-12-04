// SPDX-License-Identifier: GPL-2.0
/*
 * Minimal MediaTek /proc/ged bridge + Gralloc Extra (GE) driver for BF61 Linux 6.6.
 * Implements GE_ALLOC (0x64), GE_GET (0x65), GE_SET (0x66), GE_INFO (0x69)
 * using real anon_inode FDs (Binder-passable across processes) + 64/32-bit ioctl ABI.
 */
#include <linux/module.h>
#include <linux/proc_fs.h>
#include <linux/fs.h>
#include <linux/file.h>
#include <linux/anon_inodes.h>
#include <linux/slab.h>
#include <linux/mutex.h>
#include <linux/uaccess.h>
#include <linux/compat.h>
#include <linux/atomic.h>
#include <linux/ioctl.h>

#define GED_BRIDGE_COMMAND_GE_ALLOC	100	/* 0x64 */
#define GED_BRIDGE_COMMAND_GE_GET	101	/* 0x65 */
#define GED_BRIDGE_COMMAND_GE_SET	102	/* 0x66 */
#define GED_BRIDGE_COMMAND_GE_INFO	105	/* 0x69 */

#define GED_GE_MAX_REGIONS		64
#define GED_GE_MAX_TOTAL_BYTES		(64 * 1024)

struct ged_bridge_pkg64 {
	u32 func_id;
	s32 size;
	u64 param_in;
	s32 in_size;
	s32 pad1;
	u64 param_out;
	s32 out_size;
	s32 pad2;
};

struct ged_bridge_pkg32 {
	u32 func_id;
	s32 size;
	u32 param_in;
	s32 in_size;
	u32 param_out;
	s32 out_size;
};

struct ged_ge_obj {
	struct mutex lock;
	u64 unique_id;
	u32 region_num;
	u32 *region_offsets;	/* byte offset into data[] */
	u32 *region_sizes;	/* byte size of each region */
	u8 *data;
	u32 total_bytes;
};

static atomic64_t g_ge_unique_id = ATOMIC64_INIT(1);

static int ged_ge_release(struct inode *inode, struct file *file)
{
	struct ged_ge_obj *ge = file->private_data;

	if (ge) {
		kfree(ge->data);
		kfree(ge->region_sizes);
		kfree(ge->region_offsets);
		kfree(ge);
	}
	return 0;
}

static const struct file_operations ged_ge_fops = {
	.release = ged_ge_release,
};

static struct ged_ge_obj *ged_ge_from_fd(int fd, struct file **out_file)
{
	struct file *f = fget(fd);

	if (!f)
		return NULL;
	if (f->f_op != &ged_ge_fops || !f->private_data) {
		fput(f);
		return NULL;
	}
	*out_file = f;
	return f->private_data;
}

static int handle_ge_alloc(void __user *in_ptr, int in_sz,
			   void __user *out_ptr, int out_sz)
{
	s32 region_num;
	u32 *sizes = NULL;
	struct ged_ge_obj *ge = NULL;
	u32 i, total = 0;
	int fd;
	struct {
		s32 ge_hnd;
		s32 err;
	} out = { -1, 1 };

	if (in_sz < 4 || out_sz < 8)
		return -EINVAL;
	if (copy_from_user(&region_num, in_ptr, 4))
		return -EFAULT;
	if (region_num < 0 || region_num > GED_GE_MAX_REGIONS)
		goto out_write;
	if (in_sz < 4 + region_num * 4)
		goto out_write;

	ge = kzalloc(sizeof(*ge), GFP_KERNEL);
	if (!ge)
		goto out_write;
	mutex_init(&ge->lock);
	ge->unique_id = (u64)atomic64_inc_return(&g_ge_unique_id);
	ge->region_num = (u32)region_num;

	if (region_num > 0) {
		sizes = kmalloc_array(region_num, sizeof(u32), GFP_KERNEL);
		ge->region_offsets = kcalloc(region_num, sizeof(u32), GFP_KERNEL);
		ge->region_sizes = kcalloc(region_num, sizeof(u32), GFP_KERNEL);
		if (!sizes || !ge->region_offsets || !ge->region_sizes)
			goto err_free;
		if (copy_from_user(sizes, (u8 __user *)in_ptr + 4, region_num * 4)) {
			kfree(sizes);
			goto err_fault;
		}
		for (i = 0; i < (u32)region_num; i++) {
			if (sizes[i] > GED_GE_MAX_TOTAL_BYTES ||
			    total + sizes[i] > GED_GE_MAX_TOTAL_BYTES) {
				kfree(sizes);
				goto err_free;
			}
			ge->region_offsets[i] = total;
			ge->region_sizes[i] = sizes[i];
			total += sizes[i];
		}
		kfree(sizes);
		sizes = NULL;
	}

	ge->total_bytes = total;
	if (total > 0) {
		ge->data = kzalloc(total, GFP_KERNEL);
		if (!ge->data)
			goto err_free;
	}

	fd = anon_inode_getfd("ged_ge", &ged_ge_fops, ge, O_CLOEXEC | O_RDWR);
	if (fd < 0)
		goto err_free;

	out.ge_hnd = fd;
	out.err = 0;
	if (copy_to_user(out_ptr, &out, sizeof(out)))
		return -EFAULT;
	return 0;

err_fault:
	kfree(ge->data);
	kfree(ge->region_sizes);
	kfree(ge->region_offsets);
	kfree(ge);
	return -EFAULT;

err_free:
	kfree(sizes);
	kfree(ge->data);
	kfree(ge->region_sizes);
	kfree(ge->region_offsets);
	kfree(ge);
out_write:
	if (copy_to_user(out_ptr, &out, sizeof(out)))
		return -EFAULT;
	return 0;
}

static int handle_ge_get(void __user *in_ptr, int in_sz,
			 void __user *out_ptr, int out_sz)
{
	struct {
		s32 ge_hnd;
		s32 region_id;
		s32 u32_off;
		s32 u32_cnt;
	} in;
	struct file *f = NULL;
	struct ged_ge_obj *ge;
	s32 err = 1;
	u32 byte_off, byte_cnt;

	if (in_sz < (int)sizeof(in) || out_sz < 4)
		return -EINVAL;
	if (copy_from_user(&in, in_ptr, sizeof(in)))
		return -EFAULT;

	ge = ged_ge_from_fd(in.ge_hnd, &f);
	if (!ge)
		goto out_err;

	if (in.region_id < 0 || (u32)in.region_id >= ge->region_num ||
	    in.u32_off < 0 || in.u32_cnt < 0)
		goto out_put;

	byte_off = (u32)in.u32_off * 4;
	byte_cnt = (u32)in.u32_cnt * 4;
	if (byte_off > ge->region_sizes[in.region_id] ||
	    byte_cnt > ge->region_sizes[in.region_id] - byte_off ||
	    (u32)out_sz < 4 + byte_cnt)
		goto out_put;

	mutex_lock(&ge->lock);
	if (byte_cnt > 0 &&
	    copy_to_user((u8 __user *)out_ptr + 4,
			 ge->data + ge->region_offsets[in.region_id] + byte_off,
			 byte_cnt)) {
		mutex_unlock(&ge->lock);
		fput(f);
		return -EFAULT;
	}
	mutex_unlock(&ge->lock);
	err = 0;

out_put:
	fput(f);
out_err:
	if (copy_to_user(out_ptr, &err, 4))
		return -EFAULT;
	return 0;
}

static int handle_ge_set(void __user *in_ptr, int in_sz,
			 void __user *out_ptr, int out_sz)
{
	struct {
		s32 ge_hnd;
		s32 region_id;
		s32 u32_off;
		s32 u32_cnt;
	} in;
	struct file *f = NULL;
	struct ged_ge_obj *ge;
	s32 err = 1;
	u32 byte_off, byte_cnt;

	if (in_sz < (int)sizeof(in) || out_sz < 4)
		return -EINVAL;
	if (copy_from_user(&in, in_ptr, sizeof(in)))
		return -EFAULT;

	ge = ged_ge_from_fd(in.ge_hnd, &f);
	if (!ge)
		goto out_err;

	if (in.region_id < 0 || (u32)in.region_id >= ge->region_num ||
	    in.u32_off < 0 || in.u32_cnt < 0)
		goto out_put;

	byte_off = (u32)in.u32_off * 4;
	byte_cnt = (u32)in.u32_cnt * 4;
	if (byte_off > ge->region_sizes[in.region_id] ||
	    byte_cnt > ge->region_sizes[in.region_id] - byte_off ||
	    (u32)in_sz < sizeof(in) + byte_cnt)
		goto out_put;

	mutex_lock(&ge->lock);
	if (byte_cnt > 0 &&
	    copy_from_user(ge->data + ge->region_offsets[in.region_id] + byte_off,
			   (u8 __user *)in_ptr + sizeof(in),
			   byte_cnt)) {
		mutex_unlock(&ge->lock);
		fput(f);
		return -EFAULT;
	}
	mutex_unlock(&ge->lock);
	err = 0;

out_put:
	fput(f);
out_err:
	if (copy_to_user(out_ptr, &err, 4))
		return -EFAULT;
	return 0;
}

static int handle_ge_info(void __user *in_ptr, int in_sz,
			  void __user *out_ptr, int out_sz)
{
	s32 ge_hnd;
	struct file *f = NULL;
	struct ged_ge_obj *ge;
	struct {
		u64 unique_id;
		s32 err;
		s32 pad;
	} out = { 0, 1, 0 };

	if (in_sz < 4 || out_sz < 12)
		return -EINVAL;
	if (copy_from_user(&ge_hnd, in_ptr, 4))
		return -EFAULT;

	ge = ged_ge_from_fd(ge_hnd, &f);
	if (ge) {
		out.unique_id = ge->unique_id;
		out.err = 0;
		fput(f);
	}
	if (copy_to_user(out_ptr, &out, min_t(int, out_sz, (int)sizeof(out))))
		return -EFAULT;
	return 0;
}

static long ged_dispatch(unsigned int cmd, void __user *in_ptr, int in_sz,
			 void __user *out_ptr, int out_sz)
{
	unsigned int nr = _IOC_NR(cmd);

	switch (nr) {
	case GED_BRIDGE_COMMAND_GE_ALLOC:
		return handle_ge_alloc(in_ptr, in_sz, out_ptr, out_sz);
	case GED_BRIDGE_COMMAND_GE_GET:
		return handle_ge_get(in_ptr, in_sz, out_ptr, out_sz);
	case GED_BRIDGE_COMMAND_GE_SET:
		return handle_ge_set(in_ptr, in_sz, out_ptr, out_sz);
	case GED_BRIDGE_COMMAND_GE_INFO:
		return handle_ge_info(in_ptr, in_sz, out_ptr, out_sz);
	default:
		/* Stub non-GE GED commands cleanly with GED_OK (zeroed out buffer) */
		if (out_ptr && out_sz > 0 && out_sz <= 4096) {
			if (clear_user(out_ptr, out_sz))
				return -EFAULT;
		}
		return 0;
	}
}

static long ged_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	struct ged_bridge_pkg64 pkg;

	if (copy_from_user(&pkg, (void __user *)arg, sizeof(pkg)))
		return -EFAULT;
	return ged_dispatch(cmd, (void __user *)(uintptr_t)pkg.param_in,
			    pkg.in_size, (void __user *)(uintptr_t)pkg.param_out,
			    pkg.out_size);
}

#ifdef CONFIG_COMPAT
static long ged_compat_ioctl(struct file *file, unsigned int cmd,
			     unsigned long arg)
{
	struct ged_bridge_pkg32 pkg;

	if (copy_from_user(&pkg, compat_ptr(arg), sizeof(pkg)))
		return -EFAULT;
	return ged_dispatch(cmd, compat_ptr(pkg.param_in), pkg.in_size,
			    compat_ptr(pkg.param_out), pkg.out_size);
}
#endif

static const struct proc_ops ged_proc_ops = {
	.proc_ioctl = ged_ioctl,
#ifdef CONFIG_COMPAT
	.proc_compat_ioctl = ged_compat_ioctl,
#endif
};

static int __init bf61_ged_init(void)
{
	if (!proc_create("ged", 0666, NULL, &ged_proc_ops)) {
		pr_err("bf61_ged: failed to create /proc/ged\n");
		return -ENOMEM;
	}
	pr_info("bf61_ged: /proc/ged registered (GE_ALLOC/GET/SET/INFO + compat)\n");
	return 0;
}
subsys_initcall(bf61_ged_init);

MODULE_DESCRIPTION("BF61 Linux 6.6 minimal /proc/ged bridge for MTK gralloc_extra");
MODULE_LICENSE("GPL");

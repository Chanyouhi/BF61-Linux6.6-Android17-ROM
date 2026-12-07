// SPDX-License-Identifier: GPL-2.0
/*
 * Famue BF61 Virtual Timed-Output Vibrator -> /dev/bf61_haptic bridge
 *
 * Exposes /sys/class/timed_output/vibrator/enable (consumed natively by
 * android.hardware.vibrator-service.mediatek) and forwards duration_ms events
 * to audio.primary.mt6765.so via /dev/bf61_haptic for independent low-level
 * speaker haptic pulse synthesis (completely decoupled from STREAM_ALARM).
 */
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/poll.h>
#include <linux/spinlock.h>
#include <linux/uaccess.h>
#include <linux/wait.h>

#define HAPTIC_RING_SIZE 16

struct bf61_haptic_dev {
	struct class *cls;
	struct device *dev;
	spinlock_t lock;
	wait_queue_head_t wq;
	u32 ring[HAPTIC_RING_SIZE];
	unsigned int head;
	unsigned int tail;
};

static struct bf61_haptic_dev g_hap;

static void bf61_hap_push(u32 ms)
{
	unsigned long flags;
	unsigned int next;

	spin_lock_irqsave(&g_hap.lock, flags);
	next = (g_hap.head + 1) % HAPTIC_RING_SIZE;
	if (next == g_hap.tail)
		g_hap.tail = (g_hap.tail + 1) % HAPTIC_RING_SIZE;
	g_hap.ring[g_hap.head] = ms;
	g_hap.head = next;
	spin_unlock_irqrestore(&g_hap.lock, flags);

	wake_up_interruptible(&g_hap.wq);
}

static bool bf61_hap_pop(u32 *ms)
{
	unsigned long flags;
	bool ok = false;

	spin_lock_irqsave(&g_hap.lock, flags);
	if (g_hap.head != g_hap.tail) {
		*ms = g_hap.ring[g_hap.tail];
		g_hap.tail = (g_hap.tail + 1) % HAPTIC_RING_SIZE;
		ok = true;
	}
	spin_unlock_irqrestore(&g_hap.lock, flags);
	return ok;
}

static ssize_t enable_show(struct device *dev, struct device_attribute *attr,
			   char *buf)
{
	return sysfs_emit(buf, "0\n");
}

static ssize_t enable_store(struct device *dev, struct device_attribute *attr,
			    const char *buf, size_t count)
{
	u32 ms = 0;

	if (kstrtou32(buf, 10, &ms) < 0)
		return -EINVAL;

	if (ms > 5000)
		ms = 5000;
	bf61_hap_push(ms);
	return count;
}

static DEVICE_ATTR(enable, 0664, enable_show, enable_store);

static ssize_t bf61_hap_read(struct file *filp, char __user *buf,
			     size_t count, loff_t *ppos)
{
	u32 ms = 0;
	int ret;

	if (count < sizeof(u32))
		return -EINVAL;

	if (filp->f_flags & O_NONBLOCK) {
		if (!bf61_hap_pop(&ms))
			return -EAGAIN;
	} else {
		ret = wait_event_interruptible(g_hap.wq, bf61_hap_pop(&ms));
		if (ret)
			return ret;
	}

	if (copy_to_user(buf, &ms, sizeof(u32)))
		return -EFAULT;
	return sizeof(u32);
}

static __poll_t bf61_hap_poll(struct file *filp, poll_table *wait)
{
	unsigned long flags;
	__poll_t mask = 0;

	poll_wait(filp, &g_hap.wq, wait);
	spin_lock_irqsave(&g_hap.lock, flags);
	if (g_hap.head != g_hap.tail)
		mask = EPOLLIN | EPOLLRDNORM;
	spin_unlock_irqrestore(&g_hap.lock, flags);
	return mask;
}

static const struct file_operations bf61_hap_fops = {
	.owner = THIS_MODULE,
	.read  = bf61_hap_read,
	.poll  = bf61_hap_poll,
};

static struct miscdevice bf61_hap_misc = {
	.minor = MISC_DYNAMIC_MINOR,
	.name  = "bf61_haptic",
	.fops  = &bf61_hap_fops,
	.mode  = 0666,
};

static int __init bf61_vibrator_init(void)
{
	int ret;

	spin_lock_init(&g_hap.lock);
	init_waitqueue_head(&g_hap.wq);

	ret = misc_register(&bf61_hap_misc);
	if (ret) {
		pr_err("bf61_vibrator: misc_register failed: %d\n", ret);
		return ret;
	}

	g_hap.cls = class_create("timed_output");
	if (IS_ERR(g_hap.cls)) {
		ret = PTR_ERR(g_hap.cls);
		misc_deregister(&bf61_hap_misc);
		return ret;
	}

	g_hap.dev = device_create(g_hap.cls, NULL, MKDEV(0, 0), NULL, "vibrator");
	if (IS_ERR(g_hap.dev)) {
		ret = PTR_ERR(g_hap.dev);
		class_destroy(g_hap.cls);
		misc_deregister(&bf61_hap_misc);
		return ret;
	}

	ret = device_create_file(g_hap.dev, &dev_attr_enable);
	if (ret) {
		device_destroy(g_hap.cls, MKDEV(0, 0));
		class_destroy(g_hap.cls);
		misc_deregister(&bf61_hap_misc);
		return ret;
	}

	pr_info("bf61_vibrator: registered /sys/class/timed_output/vibrator/enable & /dev/bf61_haptic\n");
	return 0;
}

static void __exit bf61_vibrator_exit(void)
{
	device_remove_file(g_hap.dev, &dev_attr_enable);
	device_destroy(g_hap.cls, MKDEV(0, 0));
	class_destroy(g_hap.cls);
	misc_deregister(&bf61_hap_misc);
}

late_initcall(bf61_vibrator_init);
module_exit(bf61_vibrator_exit);
MODULE_DESCRIPTION("BF61 virtual timed_output vibrator to /dev/bf61_haptic bridge");
MODULE_LICENSE("GPL");

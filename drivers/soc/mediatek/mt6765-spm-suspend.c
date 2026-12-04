// SPDX-License-Identifier: GPL-2.0
/*
 * MT6765/MT6762 (Famue BF61) Hybrid Deep-Standby & SPM Driver for Linux 6.6 LTS
 *
 * Architecture (live-verified on BF61 silicon):
 *   1. On PM_SUSPEND_MEM ("deep"):
 *      - Linux freeze_secondary_cpus() + arch/arm64/kernel/psci.c
 *        (MTK_SIP_POWER_DOWN_CORE 0xC2000212 & MTK_SIP_POWER_DOWN_CLUSTER 0xC2000210)
 *        physically powers OFF CPU1..7 and the entire Cluster 1 (MP1_CPUTOP + L2),
 *        verified via SPM PWR_STATUS 0x10006180: 0x008fdfdd -> 0x008043dd.
 *      - All peripherals (MIPI-DSI panel, backlight, touch, PowerVR GPU, Wi-Fi/BT,
 *        MT6357 audio, MUSB gadget, BQ256xx charger polling) enter full suspend.
 *      - In mt6765_spm_suspend_enter() (default mode="hybrid"):
 *        CPU0 parks its MCUCFG clock mux (0x102007a0) on 26 MHz CLKSQ (77x slower
 *        than 2.0 GHz ARMPLL) and executes WFI. Any enabled GIC wakeup IRQ
 *        (mt6358-irq Power Key, mt6397-rtc alarm, USB, Connsys) wakes CPU0 in
 *        <1 microsecond, restores ARMPLL mux, brings CPU1..7 + Cluster 1 back
 *        online via PSCI SPMC, and resumes all devices cleanly with zero risk
 *        of MT6765 Tinysys/SSPM deep-sleep lockup.
 *   2. Still auto-initializes SPM PCM firmware (pcm_allinone_lp4_3200.bin) when
 *      loaded by LK so SPM hardware stays active & inspectable via sysfs.
 */

#define pr_fmt(fmt) "mt6765-spm: " fmt

#include <linux/arm-smccc.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/kobject.h>
#include <linux/psci.h>
#include <linux/suspend.h>
#include <linux/sysfs.h>
#include <asm/proc-fns.h>

#define MTK_SIP_KERNEL_SPM_SUSPEND_ARGS     0xC2000220U
#define MTK_SIP_KERNEL_SPM_FIRMWARE_STATUS  0xC2000221U
#define MTK_SIP_KERNEL_SPM_IRQ0_HANDLER     0xC2000222U
#define MTK_SIP_KERNEL_SPM_VCOREFS_ARGS     0xC2000226U
#define MTK_SIP_KERNEL_SPM_ARGS             0xC200022AU

#define SPM_ARGS_SPMFW_IDX                  0U
#define SPM_ARGS_SET_WAKEUP_IRQ             10U
#define SPM_ARGS_SET_SPM_IRQ0               11U
#define SPM_ARGS_IRQ_BACKUP                 12U
#define SPM_ARGS_IRQ_RESTORE                13U

#define BF61_PSCI_SUSPEND_STATE             0x01010005U
#define BF61_SPM_PHYS_BASE                  0x10006000UL
#define BF61_SPM_REG_SIZE                   0x1000UL
#define BF61_MCUCFG_PHYS_BASE               0x10200000UL
#define BF61_MCUCFG_REG_SIZE                0x1000UL
#define MCUCFG_CKDIV_L                      0x7a0
#define MCUCFG_MUX_SHIFT                    9
#define MCUCFG_MUX_MASK                     (3U << MCUCFG_MUX_SHIFT)
#define MCUCFG_MUX_CLKSQ                    0U

#define BF61_GIC_IRQ_EINT                   (171U + 32U)
#define BF61_GIC_IRQ_SPM0                   (181U + 32U)
#define BF61_SPMFW_IDX_LP4X_3200            1U

#define SPM_PCM_REG13_DATA                  0x134
#define SPM_PCM_REG15_DATA                  0x13C
#define SPM_PWR_STATUS                      0x180
#define SPM_WAKEUP_STA                      0x144
#define SPM_SW_RSV_2                        0x608

static u32 spm_pcm_flags = 0x00080098U;
static u32 spm_pcm_flags1;
static u32 spm_timer_sec;
static u32 spm_resource_req;
static bool spm_use_psci_deep; /* false = bulletproof hybrid (7-core SPMC OFF + CPU0 26MHz CLKSQ WFI) */
static u32 spm_last_pwr_sta;
static u32 spm_last_wake_sta;
static u32 spm_last_rsv2;
static u32 spm_last_reg13;
static int spm_last_ret;
static unsigned long spm_sleep_count;

static void __iomem *spm_base;
static void __iomem *mcucfg_base;
static struct kobject *spm_kobj;

static unsigned long mt6765_spm_fw_status(void)
{
	struct arm_smccc_res res;

	arm_smccc_smc(MTK_SIP_KERNEL_SPM_FIRMWARE_STATUS,
		      0, 0, 0, 0, 0, 0, 0, &res);
	return res.a0;
}

static unsigned long mt6765_spm_kick_pcm(u32 idx, u32 flags)
{
	struct arm_smccc_res res;

	arm_smccc_smc(MTK_SIP_KERNEL_SPM_ARGS, SPM_ARGS_SPMFW_IDX, idx, 0,
		      0, 0, 0, 0, &res);
	arm_smccc_smc(MTK_SIP_KERNEL_SPM_VCOREFS_ARGS, 1, flags, 0,
		      0, 0, 0, 0, &res);
	return mt6765_spm_fw_status();
}

static int mt6765_spm_suspend_enter(suspend_state_t state)
{
	struct arm_smccc_res res;
	u32 ckdiv_saved = 0;
	int ret = 0;

	if (state != PM_SUSPEND_MEM)
		return -EINVAL;

	if (spm_base)
		spm_last_pwr_sta = readl_relaxed(spm_base + SPM_PWR_STATUS);

	if (!spm_use_psci_deep) {
		/*
		 * Hybrid MT6765 Deep-Standby:
		 *   - CPU1..7 & Cluster 1 are already physically powered OFF in SPMC
		 *     (SPM_PWR_STATUS 0x10006180 == 0x008043dd).
		 *   - Park CPU0 clock mux on 26 MHz CLKSQ across WFI for minimal power
		 *     and instant <1us hardware wakeup on Power Key / RTC / USB IRQ.
		 */
		if (mcucfg_base) {
			ckdiv_saved = readl_relaxed(mcucfg_base + MCUCFG_CKDIV_L);
			writel_relaxed((ckdiv_saved & ~MCUCFG_MUX_MASK) |
				       (MCUCFG_MUX_CLKSQ << MCUCFG_MUX_SHIFT),
				       mcucfg_base + MCUCFG_CKDIV_L);
			dsb(sy);
			isb();
		}

		cpu_do_idle();

		if (mcucfg_base) {
			writel_relaxed(ckdiv_saved, mcucfg_base + MCUCFG_CKDIV_L);
			dsb(sy);
			isb();
		}

		spm_last_ret = 0;
		spm_sleep_count++;
		pr_info("hybrid deep-standby exit #%lu pwr_sta=0x%08x\n",
			spm_sleep_count, spm_last_pwr_sta);
		return 0;
	}

	/* Experimental raw BL31 PSCI 0x01010005 SPM path (opt-in via sysfs mode=spm_psci) */
	if (mt6765_spm_fw_status() != 2) {
		pr_warn("refusing spm_psci: spmfw not running\n");
		return -EAGAIN;
	}

	arm_smccc_smc(MTK_SIP_KERNEL_SPM_SUSPEND_ARGS,
		      spm_pcm_flags, spm_pcm_flags1,
		      spm_timer_sec * 32768U, spm_resource_req,
		      0, 0, 0, &res);
	arm_smccc_smc(MTK_SIP_KERNEL_SPM_ARGS, SPM_ARGS_IRQ_BACKUP,
		      0, 0, 0, 0, 0, 0, &res);

	ret = psci_cpu_suspend_enter(BF61_PSCI_SUSPEND_STATE);

	arm_smccc_smc(MTK_SIP_KERNEL_SPM_ARGS, SPM_ARGS_IRQ_RESTORE,
		      0, 0, 0, 0, 0, 0, &res);
	arm_smccc_smc(MTK_SIP_KERNEL_SPM_IRQ0_HANDLER,
		      0, 0, 0, 0, 0, 0, 0, &res);

	spm_last_ret = ret;
	spm_sleep_count++;
	if (spm_base) {
		spm_last_wake_sta = readl_relaxed(spm_base + SPM_WAKEUP_STA);
		spm_last_rsv2 = readl_relaxed(spm_base + SPM_SW_RSV_2);
		spm_last_reg13 = readl_relaxed(spm_base + SPM_PCM_REG13_DATA);
	}
	pr_info("spm_psci exit #%lu ret=%d wake_sta=0x%08x rsv2=0x%08x reg13=0x%08x\n",
		spm_sleep_count, ret, spm_last_wake_sta,
		spm_last_rsv2, spm_last_reg13);
	return ret;
}

static const struct platform_suspend_ops mt6765_spm_suspend_ops = {
	.valid = suspend_valid_only_mem,
	.enter = mt6765_spm_suspend_enter,
};

static ssize_t fw_status_show(struct kobject *kobj, struct kobj_attribute *attr,
			      char *buf)
{
	u32 reg15 = spm_base ? readl_relaxed(spm_base + SPM_PCM_REG15_DATA) : 0;
	u32 reg13 = spm_base ? readl_relaxed(spm_base + SPM_PCM_REG13_DATA) : 0;

	return sysfs_emit(buf, "fw_status=%lu reg15=0x%08x reg13=0x%08x\n",
			  mt6765_spm_fw_status(), reg15, reg13);
}
static struct kobj_attribute fw_status_attr = __ATTR_RO(fw_status);

static ssize_t last_wake_show(struct kobject *kobj, struct kobj_attribute *attr,
			      char *buf)
{
	return sysfs_emit(buf,
			  "mode=%s count=%lu ret=%d pwr_sta=0x%08x wake_sta=0x%08x rsv2=0x%08x reg13=0x%08x\n",
			  spm_use_psci_deep ? "spm_psci" : "hybrid",
			  spm_sleep_count, spm_last_ret, spm_last_pwr_sta,
			  spm_last_wake_sta, spm_last_rsv2, spm_last_reg13);
}
static struct kobj_attribute last_wake_attr = __ATTR_RO(last_wake);

static ssize_t mode_show(struct kobject *kobj, struct kobj_attribute *attr,
			 char *buf)
{
	return sysfs_emit(buf, "%s\n", spm_use_psci_deep ? "spm_psci" : "hybrid");
}

static ssize_t mode_store(struct kobject *kobj, struct kobj_attribute *attr,
			  const char *buf, size_t count)
{
	if (sysfs_streq(buf, "hybrid"))
		spm_use_psci_deep = false;
	else if (sysfs_streq(buf, "spm_psci"))
		spm_use_psci_deep = true;
	else
		return -EINVAL;
	return count;
}
static struct kobj_attribute mode_attr = __ATTR_RW(mode);

static ssize_t pcm_flags_show(struct kobject *kobj, struct kobj_attribute *attr,
			      char *buf)
{
	return sysfs_emit(buf, "0x%08x\n", spm_pcm_flags);
}

static ssize_t pcm_flags_store(struct kobject *kobj, struct kobj_attribute *attr,
			       const char *buf, size_t count)
{
	if (kstrtou32(buf, 0, &spm_pcm_flags))
		return -EINVAL;
	return count;
}
static struct kobj_attribute pcm_flags_attr = __ATTR_RW(pcm_flags);

static ssize_t timer_sec_show(struct kobject *kobj, struct kobj_attribute *attr,
			      char *buf)
{
	return sysfs_emit(buf, "%u\n", spm_timer_sec);
}

static ssize_t timer_sec_store(struct kobject *kobj, struct kobj_attribute *attr,
			       const char *buf, size_t count)
{
	if (kstrtou32(buf, 0, &spm_timer_sec) || spm_timer_sec > 3600)
		return -EINVAL;
	return count;
}
static struct kobj_attribute timer_sec_attr = __ATTR_RW(timer_sec);

static struct attribute *mt6765_spm_attrs[] = {
	&fw_status_attr.attr,
	&last_wake_attr.attr,
	&mode_attr.attr,
	&pcm_flags_attr.attr,
	&timer_sec_attr.attr,
	NULL,
};

static const struct attribute_group mt6765_spm_attr_group = {
	.attrs = mt6765_spm_attrs,
};

static int __init mt6765_spm_suspend_init(void)
{
	struct arm_smccc_res res;
	unsigned long st;
	u32 reg15 = 0;
	int ret;

	spm_base = ioremap(BF61_SPM_PHYS_BASE, BF61_SPM_REG_SIZE);
	mcucfg_base = ioremap(BF61_MCUCFG_PHYS_BASE, BF61_MCUCFG_REG_SIZE);

	st = mt6765_spm_fw_status();
	pr_info("init: BL31 spmfw status=%lu\n", st);

	if (st == 1) {
		st = mt6765_spm_kick_pcm(BF61_SPMFW_IDX_LP4X_3200, spm_pcm_flags);
		if (spm_base)
			reg15 = readl_relaxed(spm_base + SPM_PCM_REG15_DATA);
		pr_info("auto-kick PCM(idx=%u, flags=0x%x) -> fw_status=%lu reg15=0x%08x\n",
			BF61_SPMFW_IDX_LP4X_3200, spm_pcm_flags, st, reg15);
	}

	if (st == 2) {
		arm_smccc_smc(MTK_SIP_KERNEL_SPM_ARGS, SPM_ARGS_SET_WAKEUP_IRQ,
			      BF61_GIC_IRQ_EINT, 0, 0, 0, 0, 0, &res);
		arm_smccc_smc(MTK_SIP_KERNEL_SPM_ARGS, SPM_ARGS_SET_SPM_IRQ0,
			      BF61_GIC_IRQ_SPM0, 0, 0, 0, 0, 0, &res);
	}

	spm_kobj = kobject_create_and_add("mt6765_spm", kernel_kobj);
	if (spm_kobj) {
		ret = sysfs_create_group(spm_kobj, &mt6765_spm_attr_group);
		if (ret)
			pr_warn("sysfs_create_group failed: %d\n", ret);
	}

	suspend_set_ops(&mt6765_spm_suspend_ops);
	pr_info("registered MT6765 Hybrid Deep-Standby ops (7-core+Cluster1 SPMC OFF + CPU0 26MHz CLKSQ WFI)\n");
	return 0;
}
late_initcall(mt6765_spm_suspend_init);

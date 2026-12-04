// SPDX-License-Identifier: GPL-2.0
/*
 * MT6765/MT6762 (Famue BF61) Hybrid Deep-Standby & SPM Driver for Linux 6.6 LTS
 *
 * Default mode is the live-verified Hybrid path:
 *   - Linux freezes secondary CPUs; arch/arm64/kernel/psci.c powers CPU1..7
 *     and Cluster 1 down through the MTK SPMC SMCs.
 *   - CPU0 parks its MCUCFG clock mux on 26 MHz CLKSQ and executes WFI.
 *     Any armed GIC wake IRQ (power key, RTC, USB, connsys) wakes it.
 *   - No SPM PCM is executed, so a bad PCM index cannot hang the device.
 *
 * The true-SPM path is opt-in through /sys/kernel/mt6765_spm/mode and is
 * deliberately gated by the SPM firmware status plus a registered SPM IRQ0.
 * Wave 0 keeps that gate closed: SPM IRQ0 is added by the Wave 1 patch.
 */

#define pr_fmt(fmt) "mt6765-spm: " fmt

#include <linux/arm-smccc.h>
#include <linux/cpu.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/kobject.h>
#include <linux/of.h>
#include <linux/of_irq.h>
#include <linux/psci.h>
#include <linux/suspend.h>
#include <linux/sysfs.h>
#include <asm/proc-fns.h>

#define MTK_SIP_KERNEL_SPM_SUSPEND_ARGS     0xC2000220U
#define MTK_SIP_KERNEL_SPM_FIRMWARE_STATUS  0xC2000221U
#define MTK_SIP_KERNEL_SPM_IRQ0_HANDLER     0xC2000222U
#define MTK_SIP_KERNEL_SPM_ARGS             0xC200022AU

#define SPM_ARGS_SPMFW_IDX                  0U
#define SPM_ARGS_PCM_WDT                    8U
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

/*
 * BF61 BL31 accepts hardware GIC INTIDs for SPM_ARGS_SET_WAKEUP_IRQ and
 * SPM_ARGS_SET_SPM_IRQ0.  Do not pass Linux virqs (INTID + 32).
 */
#define BF61_GIC_INTID_EINT                 171U
#define BF61_GIC_INTID_SPM0                 181U

/*
 * The stock BF61 firmware loads pcm_allinone_lp3_1866.bin.  The stock
 * expdb log proves __spmfw_idx == 2; 1 is the LP4X/3200 image and is wrong
 * for this board.
 */
#define BF61_SPMFW_IDX                      2U

#define SPM_PCM_REG_DATA_INI                0x028
#define SPM_PCM_REG13_DATA                  0x134
#define SPM_PCM_REG15_DATA                  0x13C
#define PCM_TIMER_OUT                       0x150
#define PCM_WDT_OUT                         0x154
#define SPM_IRQ_STA                         0x158
#define SPM_PWR_STATUS                      0x180
#define SPM_PWR_STATUS_2ND                  0x184
#define SPM_WAKEUP_STA                      0x15C
#define SPM_WAKEUP_EXT_STA                  0x160
#define SPM_SW_RSV_0                        0x608
#define SPM_SW_RSV_2                        0x610

#define PCM_WDT_TIMEOUT_SEC                 30U
#define PCM_WDT_TIMEOUT                     (PCM_WDT_TIMEOUT_SEC * 32768U)
#define PCM_TIMER_MAX                       (0xffffffffU - PCM_WDT_TIMEOUT)

/*
 * SPM_FLAG_DIS_ATF_ABORT is bit 7 (0x80), not a VPROC/VSRAM DVS bit.
 * pcm_flags 0x00080098 therefore means:
 *   bit 3  DIS_VCORE_DVS
 *   bit 4  DIS_VCORE_DFS
 *   bit 7  DIS_ATF_ABORT
 *   bit 19 SUSPEND_OPTION
 * Bit 9 (DIS_VPROC_VSRAM_DVS) is not set in the stock value.
 */
static u32 spm_pcm_flags = 0x00080098U;
static u32 spm_pcm_flags1;
static u32 spm_timer_sec = 2U;
static u32 spm_resource_req;
static bool spm_use_psci_deep;
static bool spm_ready;
static DEFINE_MUTEX(spm_mode_lock);

static u32 spm_last_pwr_sta;
static u32 spm_last_wake_sta;
static u32 spm_last_wake_ext_sta;
static u32 spm_last_rsv0;
static u32 spm_last_rsv2;
static u32 spm_last_reg13;
static u32 spm_last_reg15;
static u32 spm_last_timer_out;
static u32 spm_last_wdt_out;
static u32 spm_last_assert_pc;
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

static void mt6765_spm_pcm_wdt(bool enable)
{
	struct arm_smccc_res res;

	arm_smccc_smc(MTK_SIP_KERNEL_SPM_ARGS, SPM_ARGS_PCM_WDT,
		      enable ? 1 : 0,
		      enable ? PCM_WDT_TIMEOUT_SEC : 0,
		      0, 0, 0, 0, &res);
}

static void mt6765_spm_clear_irq(void)
{
	struct arm_smccc_res res;
	u32 isr;

	if (!spm_base)
		return;

	isr = readl_relaxed(spm_base + SPM_IRQ_STA);
	if (isr)
		arm_smccc_smc(MTK_SIP_KERNEL_SPM_IRQ0_HANDLER,
			      isr, 0, 0, 0, 0, 0, 0, &res);
}

static void mt6765_spm_snapshot_wake_status(void)
{
	if (!spm_base)
		return;

	spm_last_assert_pc = readl_relaxed(spm_base + SPM_PCM_REG_DATA_INI);
	spm_last_rsv0 = readl_relaxed(spm_base + SPM_SW_RSV_0);
	spm_last_rsv2 = readl_relaxed(spm_base + SPM_SW_RSV_2);
	spm_last_wake_sta = readl_relaxed(spm_base + SPM_WAKEUP_STA);
	spm_last_wake_ext_sta = readl_relaxed(spm_base + SPM_WAKEUP_EXT_STA);
	spm_last_timer_out = readl_relaxed(spm_base + PCM_TIMER_OUT);
	spm_last_wdt_out = readl_relaxed(spm_base + PCM_WDT_OUT);
	spm_last_reg13 = readl_relaxed(spm_base + SPM_PCM_REG13_DATA);
	spm_last_reg15 = readl_relaxed(spm_base + SPM_PCM_REG15_DATA);
	spm_last_pwr_sta = readl_relaxed(spm_base + SPM_PWR_STATUS);
}

static int mt6765_spm_enter_hybrid(void)
{
	u32 ckdiv_saved = 0;
	bool mux_parked = false;

	/*
	 * Only switch the whole MCUCFG mux when CPU0 is the only online CPU.
	 * Otherwise a secondary CPU would also be dragged to 26 MHz.
	 */
	if (num_online_cpus() == 1 && mcucfg_base) {
		ckdiv_saved = readl_relaxed(mcucfg_base + MCUCFG_CKDIV_L);
		writel_relaxed((ckdiv_saved & ~MCUCFG_MUX_MASK) |
			       (MCUCFG_MUX_CLKSQ << MCUCFG_MUX_SHIFT),
			       mcucfg_base + MCUCFG_CKDIV_L);
		dsb(sy);
		isb();
		mux_parked = true;
	}

	cpu_do_idle();

	if (mux_parked) {
		writel_relaxed(ckdiv_saved, mcucfg_base + MCUCFG_CKDIV_L);
		dsb(sy);
		isb();
	}

	spm_last_pwr_sta = spm_base ?
		readl_relaxed(spm_base + SPM_PWR_STATUS) : 0;
	spm_last_ret = 0;
	spm_sleep_count++;
	pr_info("hybrid deep-standby exit #%lu pwr_sta=0x%08x mux=%s\n",
		spm_sleep_count, spm_last_pwr_sta,
		mux_parked ? "parked" : "skipped");
	return 0;
}

static int mt6765_spm_enter_spm(void)
{
	struct arm_smccc_res res;
	u32 timer_val;
	int ret;

	if (!spm_ready)
		return -EAGAIN;

	/*
	 * suspend_enter() has frozen the secondary CPUs before ->enter(), so
	 * this is the first point where the single-CPU precondition is true.
	 * Do not put this check in ->begin(): all CPUs are still online there.
	 */
	if (num_online_cpus() != 1) {
		pr_err("refusing spm_psci: %u CPUs online\n", num_online_cpus());
		return -EAGAIN;
	}

	if (mt6765_spm_fw_status() != 2) {
		pr_err("refusing spm_psci: SPM firmware is not ready\n");
		return -EAGAIN;
	}

	spm_last_pwr_sta = readl_relaxed(spm_base + SPM_PWR_STATUS);
	timer_val = spm_timer_sec ? spm_timer_sec * 32768U : PCM_TIMER_MAX;

	/*
	 * Keep the PCM watchdog armed for every true-SPM test.  If the PCM
	 * never returns, BL31 resets the SoC instead of leaving it wedged.
	 */
	mt6765_spm_pcm_wdt(true);

	arm_smccc_smc(MTK_SIP_KERNEL_SPM_SUSPEND_ARGS,
		      spm_pcm_flags, spm_pcm_flags1, timer_val,
		      spm_resource_req, 0, 0, 0, &res);

	arm_smccc_smc(MTK_SIP_KERNEL_SPM_ARGS, SPM_ARGS_IRQ_BACKUP,
		      0, 0, 0, 0, 0, 0, &res);

	ret = psci_cpu_suspend_enter(BF61_PSCI_SUSPEND_STATE);

	arm_smccc_smc(MTK_SIP_KERNEL_SPM_ARGS, SPM_ARGS_IRQ_RESTORE,
		      0, 0, 0, 0, 0, 0, &res);

	mt6765_spm_snapshot_wake_status();
	mt6765_spm_clear_irq();
	mt6765_spm_pcm_wdt(false);

	spm_last_ret = ret;
	spm_sleep_count++;
	pr_info("spm_psci exit #%lu ret=%d assert_pc=0x%08x wake=0x%08x ext=0x%08x rsv0=0x%08x rsv2=0x%08x timer=0x%08x wdt=0x%08x\n",
		spm_sleep_count, ret, spm_last_assert_pc, spm_last_wake_sta,
		spm_last_wake_ext_sta, spm_last_rsv0, spm_last_rsv2,
		spm_last_timer_out, spm_last_wdt_out);
	return ret;
}

static int mt6765_spm_suspend_enter(suspend_state_t state)
{
	if (state != PM_SUSPEND_MEM)
		return -EINVAL;

	if (spm_use_psci_deep)
		return mt6765_spm_enter_spm();

	return mt6765_spm_enter_hybrid();
}

static int mt6765_spm_valid(suspend_state_t state)
{
	if (state != PM_SUSPEND_MEM)
		return 0;

	/* Without both mappings the driver is not registered; be explicit. */
	if (!spm_base || !mcucfg_base)
		return 0;

	if (!spm_use_psci_deep)
		return 1;

	return spm_ready ? 1 : 0;
}

static int mt6765_spm_begin(suspend_state_t state)
{
	if (state != PM_SUSPEND_MEM)
		return -EINVAL;

	if (spm_use_psci_deep && (!spm_ready || mt6765_spm_fw_status() != 2))
		return -EAGAIN;

	return 0;
}

static int mt6765_spm_prepare(void)
{
	if (spm_use_psci_deep &&
	    (!spm_ready || mt6765_spm_fw_status() != 2 || pm_wakeup_pending()))
		return -EBUSY;

	return 0;
}

static void mt6765_spm_finish(void)
{
	if (spm_last_ret || spm_last_assert_pc)
		pr_warn("finish: ret=%d assert_pc=0x%08x wake=0x%08x\n",
			spm_last_ret, spm_last_assert_pc, spm_last_wake_sta);
}

static void mt6765_spm_end(void)
{
}

static void mt6765_spm_recover(void)
{
	mt6765_spm_pcm_wdt(false);
	pr_err("recover: disarmed PCM WDT\n");
}

static const struct platform_suspend_ops mt6765_spm_suspend_ops = {
	.valid = mt6765_spm_valid,
	.begin = mt6765_spm_begin,
	.prepare = mt6765_spm_prepare,
	.enter = mt6765_spm_suspend_enter,
	.finish = mt6765_spm_finish,
	.end = mt6765_spm_end,
	.recover = mt6765_spm_recover,
};

static ssize_t fw_status_show(struct kobject *kobj, struct kobj_attribute *attr,
			      char *buf)
{
	u32 pwr = spm_base ? readl_relaxed(spm_base + SPM_PWR_STATUS) : 0;
	u32 pwr2 = spm_base ? readl_relaxed(spm_base + SPM_PWR_STATUS_2ND) : 0;
	u32 reg15 = spm_base ? readl_relaxed(spm_base + SPM_PCM_REG15_DATA) : 0;
	u32 reg13 = spm_base ? readl_relaxed(spm_base + SPM_PCM_REG13_DATA) : 0;

	return sysfs_emit(buf,
			  "fw_status=%lu ready=%d pwr=0x%08x pwr2=0x%08x reg15=0x%08x reg13=0x%08x\n",
			  mt6765_spm_fw_status(), spm_ready, pwr, pwr2,
			  reg15, reg13);
}
static struct kobj_attribute fw_status_attr = __ATTR_RO(fw_status);

static ssize_t last_wake_show(struct kobject *kobj, struct kobj_attribute *attr,
			      char *buf)
{
	return sysfs_emit(buf,
			  "mode=%s count=%lu ret=%d assert_pc=0x%08x pwr=0x%08x wake=0x%08x ext=0x%08x rsv0=0x%08x rsv2=0x%08x reg13=0x%08x reg15=0x%08x timer=0x%08x wdt=0x%08x\n",
			  spm_use_psci_deep ? "spm_psci" : "hybrid",
			  spm_sleep_count, spm_last_ret, spm_last_assert_pc,
			  spm_last_pwr_sta, spm_last_wake_sta,
			  spm_last_wake_ext_sta, spm_last_rsv0, spm_last_rsv2,
			  spm_last_reg13, spm_last_reg15, spm_last_timer_out,
			  spm_last_wdt_out);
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
	int ret = 0;

	mutex_lock(&spm_mode_lock);
	if (sysfs_streq(buf, "hybrid")) {
		spm_use_psci_deep = false;
	} else if (sysfs_streq(buf, "spm_psci")) {
		if (!spm_ready)
			ret = -EPERM;
		else
			spm_use_psci_deep = true;
	} else {
		ret = -EINVAL;
	}
	mutex_unlock(&spm_mode_lock);

	return ret ? ret : count;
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
	u32 val;
	int ret = kstrtou32(buf, 0, &val);

	if (ret)
		return ret;
	spm_pcm_flags = val;
	return count;
}
static struct kobj_attribute pcm_flags_attr = __ATTR_RW(pcm_flags);

static ssize_t pcm_flags1_show(struct kobject *kobj, struct kobj_attribute *attr,
			       char *buf)
{
	return sysfs_emit(buf, "0x%08x\n", spm_pcm_flags1);
}

static ssize_t pcm_flags1_store(struct kobject *kobj, struct kobj_attribute *attr,
				const char *buf, size_t count)
{
	u32 val;
	int ret = kstrtou32(buf, 0, &val);

	if (ret)
		return ret;
	spm_pcm_flags1 = val;
	return count;
}
static struct kobj_attribute pcm_flags1_attr = __ATTR_RW(pcm_flags1);

static ssize_t timer_sec_show(struct kobject *kobj, struct kobj_attribute *attr,
			      char *buf)
{
	return sysfs_emit(buf, "%u\n", spm_timer_sec);
}

static ssize_t timer_sec_store(struct kobject *kobj, struct kobj_attribute *attr,
			       const char *buf, size_t count)
{
	u32 val;
	int ret = kstrtou32(buf, 0, &val);

	if (ret || val > 3600)
		return -EINVAL;
	spm_timer_sec = val;
	return count;
}
static struct kobj_attribute timer_sec_attr = __ATTR_RW(timer_sec);

static struct attribute *mt6765_spm_attrs[] = {
	&fw_status_attr.attr,
	&last_wake_attr.attr,
	&mode_attr.attr,
	&pcm_flags_attr.attr,
	&pcm_flags1_attr.attr,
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
	int ret;

	spm_base = ioremap(BF61_SPM_PHYS_BASE, BF61_SPM_REG_SIZE);
	mcucfg_base = ioremap(BF61_MCUCFG_PHYS_BASE, BF61_MCUCFG_REG_SIZE);
	if (!spm_base || !mcucfg_base) {
		pr_err("ioremap failed (spm=%p mcucfg=%p); leaving s2idle only\n",
		       spm_base, mcucfg_base);
		if (spm_base)
			iounmap(spm_base);
		if (mcucfg_base)
			iounmap(mcucfg_base);
		spm_base = NULL;
		mcucfg_base = NULL;
		return -ENOMEM;
	}

	/* Select the stock PCM image explicitly; do not use index 1. */
	arm_smccc_smc(MTK_SIP_KERNEL_SPM_ARGS, SPM_ARGS_SPMFW_IDX,
		      BF61_SPMFW_IDX, 0, 0, 0, 0, 0, &res);

	st = mt6765_spm_fw_status();
	pr_info("init: BL31 spmfw status=%lu, pcm_idx=%u\n", st, BF61_SPMFW_IDX);

	if (st == 2) {
		/* Hardware GIC INTIDs, not Linux virqs. */
		arm_smccc_smc(MTK_SIP_KERNEL_SPM_ARGS, SPM_ARGS_SET_WAKEUP_IRQ,
			      BF61_GIC_INTID_EINT, 0, 0, 0, 0, 0, &res);
		arm_smccc_smc(MTK_SIP_KERNEL_SPM_ARGS, SPM_ARGS_SET_SPM_IRQ0,
			      BF61_GIC_INTID_SPM0, 0, 0, 0, 0, 0, &res);
	}

	/*
	 * Wave 0 deliberately leaves spm_ready false because SPM IRQ0 is not
	 * requested yet.  The Wave 1 S0 patch installs the IRQ handler and
	 * then this becomes true only when BL31 reports fw_status == 2.
	 */
	spm_ready = false;

	spm_kobj = kobject_create_and_add("mt6765_spm", kernel_kobj);
	if (spm_kobj) {
		ret = sysfs_create_group(spm_kobj, &mt6765_spm_attr_group);
		if (ret)
			pr_warn("sysfs_create_group failed: %d\n", ret);
	}

	suspend_set_ops(&mt6765_spm_suspend_ops);
	pr_info("registered MT6765 suspend ops: hybrid default, true SPM gated\n");
	return 0;
}
late_initcall(mt6765_spm_suspend_init);

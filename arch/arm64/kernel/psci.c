// SPDX-License-Identifier: GPL-2.0-only
/*
 *
 * Copyright (C) 2013 ARM Limited
 *
 * Author: Will Deacon <will.deacon@arm.com>
 */

#define pr_fmt(fmt) "psci: " fmt

#include <linux/init.h>
#include <linux/export.h>
#include <linux/of.h>
#include <linux/smp.h>
#include <linux/delay.h>
#include <linux/psci.h>
#include <linux/mm.h>
#include <linux/arm-smccc.h>

#include <uapi/linux/psci.h>

#include <asm/cpu_ops.h>
#include <asm/errno.h>
#include <asm/smp_plat.h>

/*
 * BF61: Hybrid mode wants the MTK SPMC core/cluster power-down SMCs so that
 * CPU1..7 and Cluster 1 really enter the powered-off state.  True-SPM tests
 * can set this to true to isolate the SPM PCM from C3 Cluster1 PDN.
 */
bool mtk_psci_cluster_pdn_skip;
EXPORT_SYMBOL_GPL(mtk_psci_cluster_pdn_skip);

static int __init cpu_psci_cpu_init(unsigned int cpu)
{
	return 0;
}

static int __init cpu_psci_cpu_prepare(unsigned int cpu)
{
	if (!psci_ops.cpu_on) {
		pr_err("no cpu_on method, not booting CPU%d\n", cpu);
		return -ENODEV;
	}

	return 0;
}

static int cpu_psci_cpu_boot(unsigned int cpu)
{
	phys_addr_t pa_secondary_entry = __pa_symbol(secondary_entry);
	int err = psci_ops.cpu_on(cpu_logical_map(cpu), pa_secondary_entry);
	if (err)
		pr_err("failed to boot CPU%d (%d)\n", cpu, err);

	return err;
}

#ifdef CONFIG_HOTPLUG_CPU
static bool cpu_psci_cpu_can_disable(unsigned int cpu)
{
	return !psci_tos_resident_on(cpu);
}

static int cpu_psci_cpu_disable(unsigned int cpu)
{
	/* Fail early if we don't have CPU_OFF support */
	if (!psci_ops.cpu_off)
		return -EOPNOTSUPP;

	/* Trusted OS will deny CPU_OFF */
	if (psci_tos_resident_on(cpu))
		return -EPERM;

	return 0;
}

static void cpu_psci_cpu_die(unsigned int cpu)
{
	/*
	 * There are no known implementations of PSCI actually using the
	 * power state field, pass a sensible default for now.
	 */
	u32 state = PSCI_POWER_STATE_TYPE_POWER_DOWN <<
		    PSCI_0_2_POWER_STATE_TYPE_SHIFT;

	psci_ops.cpu_off(state);
}

static int cpu_psci_cpu_kill(unsigned int cpu)
{
	int err;
	unsigned long start, end;

	if (!psci_ops.affinity_info)
		return 0;
	/*
	 * cpu_kill could race with cpu_die and we can
	 * potentially end up declaring this cpu undead
	 * while it is dying. So, try again a few times.
	 */

	start = jiffies;
	end = start + msecs_to_jiffies(100);
	do {
		err = psci_ops.affinity_info(cpu_logical_map(cpu), 0);
		if (err == PSCI_0_2_AFFINITY_LEVEL_OFF) {
			/*
			 * MT6765/MT6762 EL3 BL31 does not drop SPMC core/cluster power
			 * inside PSCI_CPU_OFF; it requires MTK_SIP_POWER_DOWN_CORE
			 * (0xC2000212) and MTK_SIP_POWER_DOWN_CLUSTER (0xC2000210)
			 * after AFFINITY_LEVEL_OFF so subsequent PSCI_CPU_ON produces
			 * a real SPMC 0->1 power-on reset edge.
			 */
			if ((of_machine_is_compatible("mediatek,mt6765") ||
			     of_machine_is_compatible("mediatek,mt6762")) &&
			    !mtk_psci_cluster_pdn_skip) {
				struct arm_smccc_res smc_res;
				unsigned int cluster;
				unsigned int c, first;
				bool cluster_busy = false;

				if (cpu >= 8) {
					pr_err("CPU%d is outside MT6765 cluster map\n", cpu);
					return -EINVAL;
				}

				cluster = cpu / 4;
				if (cluster > 1) {
					pr_err("CPU%d maps to invalid cluster %u\n",
					       cpu, cluster);
					return -EINVAL;
				}
				first = cluster * 4;

				arm_smccc_smc(0xC2000212UL, cpu, 0, 0, 0, 0, 0, 0, &smc_res);
				for (c = first; c < first + 4; c++) {
					if (cpu_online(c)) {
						cluster_busy = true;
						break;
					}
				}
				if (!cluster_busy)
					arm_smccc_smc(0xC2000210UL, cluster, 0, 0, 0, 0, 0, 0, &smc_res);
			}
			pr_info("CPU%d killed (polled %d ms)\n", cpu,
				jiffies_to_msecs(jiffies - start));
			return 0;
		}

		usleep_range(100, 1000);
	} while (time_before(jiffies, end));

	pr_warn("CPU%d may not have shut down cleanly (AFFINITY_INFO reports %d)\n",
			cpu, err);
	return -ETIMEDOUT;
}
#endif

const struct cpu_operations cpu_psci_ops = {
	.name		= "psci",
	.cpu_init	= cpu_psci_cpu_init,
	.cpu_prepare	= cpu_psci_cpu_prepare,
	.cpu_boot	= cpu_psci_cpu_boot,
#ifdef CONFIG_HOTPLUG_CPU
	.cpu_can_disable = cpu_psci_cpu_can_disable,
	.cpu_disable	= cpu_psci_cpu_disable,
	.cpu_die	= cpu_psci_cpu_die,
	.cpu_kill	= cpu_psci_cpu_kill,
#endif
};


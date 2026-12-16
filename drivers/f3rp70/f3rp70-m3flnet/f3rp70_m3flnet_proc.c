// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/fs.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>

#include "f3rp70_m3flnet_internal.h"

static void f3rp70_m3flnet_proc_print_nodes(struct seq_file *m,
					    const u16 words[F3RP70_M3FLNET_NODE_WORDS])
{
	unsigned int k;

	for (k = 0; k < F3RP70_M3FLNET_NODE_WORDS; k++) {
		if (k > 0U && (k % F3RP70_M3FLNET_PROC_WORDS_PER_LINE) == 0U)
			seq_puts(m, "\n  ");
		seq_printf(m, "0x%04X ", (unsigned int)words[k]);
	}
	seq_puts(m, "\n");
}

static const char *f3rp70_m3flnet_proc_almerr_str(u16 almerr)
{
	if (almerr == F3RP70_M3FLNET_ALMERR_NORMAL)
		return "NORMAL";
	if (almerr == F3RP70_M3FLNET_ALMERR_WARNING)
		return "WARNING";
	return "ALARM";
}

static int f3rp70_m3flnet_proc_show(struct seq_file *m, void *v)
{
	struct f3rp70_m3flnet *flnet = m->private;
	unsigned int j, i;

	(void)v;

	mutex_lock(&flnet->status_lock);

	seq_puts(m, "[CPU Status]\n");
	seq_printf(m, " Link Refresh      = %-5s\n",
		   flnet->started ? "START" : "STOP");
	if (!flnet->ms_mode)
		seq_printf(m, " Ticks             = %d\n", flnet->ticks);
	else
		seq_printf(m, " Delay[ms]         = %d\n", flnet->ticks);

	seq_printf(m, " Operation Status  = %-5s\n",
		   flnet->cpusts.runstp == F3RP70_M3FLNET_RUNSTP_RUN ?
		   "RUN" : "STOP");
	seq_printf(m, " Error Information = %-8s\n",
		   f3rp70_m3flnet_proc_almerr_str(flnet->cpusts.almerr));
	seq_printf(m, " User Error Code   = 0x%04X\n",
		   (unsigned int)flnet->cpusts.errcode);

	for (j = 0; j < F3RP70_M3FLNET_MAX_MODULES; j++) {
		const struct f3rp70_m3flnet_mod_state *mod = &flnet->mods[j];

		if (j >= flnet->modnum || !mod->sys_no)
			continue;

		seq_printf(m, "[System No.%u]\n", (unsigned int)mod->sys_no);
		seq_printf(m, " Slot = %2u\n", (unsigned int)mod->slot);
		seq_printf(m, " Local node number = %2u\n",
			   (unsigned int)mod->myndno);
		seq_printf(m, " Refresh time = %u us\n", mod->rfrs_time_us);

		seq_puts(m, " <Refreshing range>\n  ");
		f3rp70_m3flnet_proc_print_nodes(m, flnet->refnode[j]);

		seq_puts(m, " <Participation Status>\n  ");
		f3rp70_m3flnet_proc_print_nodes(m, flnet->link_sts[j].online);

		seq_puts(m, " <Upper layer Status>\n  ");
		f3rp70_m3flnet_proc_print_nodes(m, flnet->link_sts[j].rdy);

		seq_puts(m, " <Operation Status>\n  ");
		f3rp70_m3flnet_proc_print_nodes(m, flnet->link_sts[j].run);

		seq_puts(m, " <Data Validity>\n  ");
		f3rp70_m3flnet_proc_print_nodes(m, flnet->link_sts[j].refresh);

		seq_puts(m, " <Data Allocation>\n");
		seq_puts(m, "  Node   COM1:Start    COM1:Size   COM2:Start    COM2:Size\n");

		for (i = 0; i < F3RP70_M3FLNET_MAX_NODES; i++) {
			if (mod->myndno == i + 1U) {
				if (mod->myinf.l_address || mod->myinf.l_size ||
				    mod->myinf.w_address || mod->myinf.w_size) {
					seq_printf(m,
						   " * %3u         %4u         %4u         %4u         %4u\n",
						   i + 1U,
						   (unsigned int)mod->myinf.l_address,
						   (unsigned int)mod->myinf.l_size,
						   (unsigned int)mod->myinf.w_address,
						   (unsigned int)mod->myinf.w_size);
				}
			} else {
				const struct f3rp70_m3flnet_stninf *stn =
					&flnet->stninf[j][i];

				if (stn->l_address || stn->l_size ||
				    stn->w_address || stn->w_size) {
					seq_printf(m,
						   "   %3u         %4u         %4u         %4u         %4u\n",
						   i + 1U,
						   (unsigned int)stn->l_address,
						   (unsigned int)stn->l_size,
						   (unsigned int)stn->w_address,
						   (unsigned int)stn->w_size);
				}
			}
		}
		seq_puts(m, "\n");
	}

	mutex_unlock(&flnet->status_lock);
	return 0;
}

static int f3rp70_m3flnet_proc_open(struct inode *inode, struct file *file)
{
	return single_open(file, f3rp70_m3flnet_proc_show, pde_data(inode));
}

const struct proc_ops __f3rp70_m3flnet_proc_ops = {
	.proc_open = f3rp70_m3flnet_proc_open,
	.proc_read = seq_read,
	.proc_lseek = seq_lseek,
	.proc_release = single_release,
};

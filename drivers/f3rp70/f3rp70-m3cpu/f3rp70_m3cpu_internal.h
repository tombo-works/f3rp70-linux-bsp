/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_M3CPU_INTERNAL_H
#define F3RP70_M3CPU_INTERNAL_H

#include <linux/atomic.h>
#include <linux/build_bug.h>
#include <linux/fs.h>
#include <linux/interrupt.h>
#include <linux/kref.h>
#include <linux/miscdevice.h>
#include <linux/mutex.h>
#include <linux/notifier.h>
#include <linux/wait.h>
#include <linux/workqueue.h>

#include "f3rp70_bus.h"
#include "f3rp70_m3cpu.h"
#include "f3rp70_m3cpu_event_ring.h"
#include "f3rp70_m3cpu_mcmd.h"
#include "f3rp70_m3cpu_uapi.h"
#include "f3rp70_syshw.h"

static_assert(sizeof(struct m3cpu_notify_irq) == 16, "m3cpu_notify_irq ABI");
static_assert(sizeof(struct m3cpu_notify_signal) == 16,
	      "m3cpu_notify_signal ABI");
static_assert(sizeof(struct m3cpu_access_com) == 8 + sizeof(void *),
	      "m3cpu_access_com ABI");
static_assert(sizeof(struct m3cpu_cmd_request) == 1038,
	      "m3cpu_cmd_request ABI");
static_assert(sizeof(struct m3cpu_cmd_response) == 1040,
	      "m3cpu_cmd_response ABI");
static_assert(sizeof(struct m3cpu_cmd) == 2082, "m3cpu_cmd ABI");

#define F3RP70_M3CPU_MOD_TYPE_MASK	0xf000U
#define F3RP70_M3CPU_MOD_TYPE_CPU	0x8000U

struct f3rp70_m3cpu {
	struct device *dev;
	struct f3rp70_bus *bus;
	struct f3rp70_syshw *syshw;
	struct kref ref;
	/*
	 * Lock order: cmd_lock[slot] -> lock -> f3rp70-bus / f3rp70-syshw lock.
	 * Never hold cpu->lock across wait_event_*() in M-command transactions.
	 */
	struct mutex lock;
	struct mutex cmd_lock[F3RP70_M3CPU_SLOTS]; /* Per-slot M-command lock */
	wait_queue_head_t cmd_wq[F3RP70_M3CPU_SLOTS];
	atomic_t cmd_seq[F3RP70_M3CPU_SLOTS];
	bool removing;
	struct miscdevice misc;
	int irq;
	bool irq_enabled;
	int qid[F3RP70_M3CPU_SLOTS];
	struct f3rp70_m3cpu_event_ring_state ring_state;
	struct notifier_block iot_nb;
	bool iot_nb_registered;
	struct work_struct subunit_sync_work;
	atomic_t pending_subunit_sync;
	u32 sndcnt;
	u64 failures;
};

void __f3rp70_m3cpu_driver_free(struct kref *ref);
int __f3rp70_m3cpu_publish(struct f3rp70_m3cpu *cpu);
void __f3rp70_m3cpu_unpublish(struct f3rp70_m3cpu *cpu);
extern const struct file_operations __f3rp70_m3cpu_chrdev_fops;

void __f3rp70_m3cpu_event_mask_irq_locked(struct f3rp70_m3cpu *cpu);
void __f3rp70_m3cpu_event_update_irq_locked(struct f3rp70_m3cpu *cpu);
void __f3rp70_m3cpu_event_wake_all_cmds_locked(struct f3rp70_m3cpu *cpu);
int __f3rp70_m3cpu_event_register(struct f3rp70_m3cpu *cpu, unsigned int slot,
				  bool enable, int qid);
int __f3rp70_m3cpu_event_send(struct f3rp70_m3cpu *cpu,
			      const struct m3cpu_notify_signal *signal);
int __f3rp70_m3cpu_event_send_mcom(struct f3rp70_m3cpu *cpu,
				   unsigned int target_slot, u16 req_id);
int __f3rp70_m3cpu_client_access_cmd(struct f3rp70_m3cpu *cpu,
				     struct m3cpu_cmd *cmd, bool little_endian);
void __f3rp70_m3cpu_event_stop(struct f3rp70_m3cpu *cpu);
int __f3rp70_m3cpu_event_iot_notify(struct notifier_block *nb,
				    unsigned long unit_mask, void *data);
void __f3rp70_m3cpu_event_subunit_sync_work(struct work_struct *work);
irqreturn_t __f3rp70_m3cpu_event_irq_thread(int irq, void *context);

#endif

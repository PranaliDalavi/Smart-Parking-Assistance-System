/*
 * scheduler.c
 *
 *  Created on: Dec 13, 2026
 *      Author: prana
 */

#include "scheduler.h"
#include <stddef.h>          /* NULL */

void scheduler_init(SchedulerTask *tasks, uint32_t count, uint32_t now_ms) {
	if (tasks != NULL) {
		for (uint32_t i = 0U; i < count; i++) {
			tasks[i].last_run_ms = now_ms;   /* first run one period from now */
		}
	}
}

void scheduler_run(SchedulerTask *tasks, uint32_t count, uint32_t now_ms) {
	if (tasks != NULL) {
		for (uint32_t i = 0U; i < count; i++) {
			if ((now_ms - tasks[i].last_run_ms) >= tasks[i].period_ms) {
				tasks[i].last_run_ms += tasks[i].period_ms;
				if(tasks[i].run != NULL) {
					tasks[i].run();
				}
			}
		}
	}
}

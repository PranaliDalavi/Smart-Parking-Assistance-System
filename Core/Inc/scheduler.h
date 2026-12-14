/*
 * scheduler.h
 *
 *  Created on: Dec 13, 2026
 *      Author: prana
 */

#ifndef INC_SCHEDULER_H_
#define INC_SCHEDULER_H_

#include <stdint.h>

/* 1. typedef for the function pointer: a task takes nothing, returns nothing */
typedef void (*TaskFunction)(void);

/* 2. one task = function + period + last run time */
typedef struct{
	TaskFunction run;
	uint32_t period_ms;
	uint32_t last_run_ms;
}SchedulerTask;

/* 3. the two public functions (with a short doc comment each) */
void scheduler_init(SchedulerTask *tasks, uint32_t count, uint32_t now_ms);
void scheduler_run(SchedulerTask *tasks, uint32_t count, uint32_t now_ms);

#endif /* INC_SCHEDULER_H_ */

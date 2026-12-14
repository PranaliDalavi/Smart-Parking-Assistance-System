/*
 * timing.c
 *
 *  Created on: Dec 14, 2026
 *      Author: prana
 */

#include "timing.h"
#include "stm32f4xx.h"   /* CMSIS register definitions: DWT, CoreDebug */

/* worst (longest) duration seen per task, in CPU cycles (1 cycle = 1/168 MHz) */
static volatile uint32_t max_cycles[TIMING_COUNT];

void timing_init(void) {
	CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;   /* power the trace block */
	DWT->CYCCNT = 0U;                                  /* start from 0 */
	DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;               /* start counting */
}

uint32_t timing_start(void) {
	return DWT->CYCCNT;
}

void timing_stop(TimingId id, uint32_t start) {
	uint32_t elapsed = DWT->CYCCNT - start;

	if ((id < TIMING_COUNT) && (elapsed > max_cycles[id])) {
		max_cycles[id] = elapsed;
	}
}

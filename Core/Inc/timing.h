/*
 * timing.h
 *
 *  Created on: Dec 14, 2026
 *      Author: prana
 */

#ifndef INC_TIMING_H_
#define INC_TIMING_H_

#include <stdint.h>

typedef enum {
	TIMING_SENSOR = 0,
	TIMING_LEDS,
	TIMING_STATUS,
	TIMING_COUNT          /* number of measured tasks */
} TimingId;

void     timing_init(void);                          /* enable the DWT cycle counter */
uint32_t timing_start(void);                         /* returns the current cycle count */
void     timing_stop(TimingId id, uint32_t start);   /* stores the max duration per task */

\
#endif /* INC_TIMING_H_ */

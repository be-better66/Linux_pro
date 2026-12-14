#ifndef __BOARD_TIME_H__
#define __BOARD_TIME_H__

#include <stdint.h>

/*
 * Millisecond / microsecond time base on the Cortex-M4 DWT cycle counter.
 * Independent of SysTick, so it does not disturb the blocking Delay_ms().
 */
void     BoardTime_Init(void);
uint32_t BoardTime_Ms(void);
uint32_t BoardTime_Us(void);

#endif

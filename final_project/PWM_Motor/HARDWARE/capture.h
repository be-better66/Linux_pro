#ifndef _CAPTURE_H_
#define _CAPTURE_H_

#include <stdint.h>

/*
 * MG310 encoder A channel -> PC6 / TIM8_CH1, PWM input capture.
 * CCR1 = period between two rising edges (1 us tick).
 *
 * CAPTURE_PULSES_PER_REV is the number of A-channel pulses per output-shaft
 * revolution: 13 PPR * 20.409 gear ratio = 265.3. If PC6 is fed by a
 * different signal (e.g. one slot per revolution), change this value.
 */
#define CAPTURE_PULSES_PER_REV  265.317f

void     TIM8_Capture_Init(void);
float    Capture_GetRpm(void);
uint32_t Capture_GetPeriodUs(void);
int      Capture_IsAlive(void);

#endif

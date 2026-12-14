#ifndef _PWM_H_
#define _PWM_H_

#include <stdint.h>

void PWM_LED_Init(void);

/*
 * TB6612 two-PWM wiring:
 *   PWMA tied to 3.3 V, AIN1 -> PE5 (TIM9_CH1), AIN2 -> PE6 (TIM9_CH2)
 *   speed 0..1000, dir 1 = forward, 2 = reverse, 0 = coast
 */
void PWM_Motor_Init(void);
void Motor_Config(uint16_t speed, uint16_t dir);

#endif

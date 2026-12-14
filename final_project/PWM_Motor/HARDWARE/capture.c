#include "capture.h"
#include "board_time.h"
#include "stm32f4xx.h"

static volatile uint32_t s_period_us;
static volatile uint32_t s_last_ms;
static volatile uint32_t s_edges;

/*
 * TIM8 = 168 MHz on APB2.
 * PSC = 839 -> 200 kHz -> 5 us per tick.
 * ARR = 0xFFFF -> 327.7 ms max period, about 0.69 rpm minimum.
 * (Old 1 us tick overflowed above 65.5 ms, i.e. below 3.45 rpm, and the
 *  wrapped CCR1 produced fake high-rpm spikes.)
 */
#define CAPTURE_TICK_US       5U
#define CAPTURE_MIN_PERIOD_US 300U   /* reject noise; ~754 rpm max */

void TIM8_Capture_Init(void)
{
    GPIO_InitTypeDef        gpio;
    TIM_TimeBaseInitTypeDef tb;
    TIM_ICInitTypeDef       ic;
    NVIC_InitTypeDef        nvic;

    RCC_AHB1PeriphClockCmd(RCC_AHB1Periph_GPIOC, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_TIM8, ENABLE);

    /* PC6 = TIM8_CH1 */
    gpio.GPIO_Pin   = GPIO_Pin_6;
    gpio.GPIO_Mode  = GPIO_Mode_AF;
    gpio.GPIO_OType = GPIO_OType_PP;
    gpio.GPIO_PuPd  = GPIO_PuPd_DOWN;
    gpio.GPIO_Speed = GPIO_Speed_100MHz;
    GPIO_Init(GPIOC, &gpio);
    GPIO_PinAFConfig(GPIOC, GPIO_PinSource6, GPIO_AF_TIM8);

    TIM_TimeBaseStructInit(&tb);
    tb.TIM_Prescaler     = 840 - 1;
    tb.TIM_CounterMode   = TIM_CounterMode_Up;
    tb.TIM_Period        = 0xFFFF;
    tb.TIM_ClockDivision = TIM_CKD_DIV1;
    TIM_TimeBaseInit(TIM8, &tb);

    TIM_ICStructInit(&ic);
    ic.TIM_Channel     = TIM_Channel_1;
    ic.TIM_ICPolarity  = TIM_ICPolarity_Rising;
    ic.TIM_ICSelection = TIM_ICSelection_DirectTI;
    ic.TIM_ICPrescaler = TIM_ICPSC_DIV1;
    ic.TIM_ICFilter    = 0x0A;

    TIM_PWMIConfig(TIM8, &ic);

    /* PWM input mode: TI1FP1 resets the counter, CCR1 = period, CCR2 = high. */
    TIM_SelectInputTrigger(TIM8, TIM_TS_TI1FP1);
    TIM_SelectSlaveMode(TIM8, TIM_SlaveMode_Reset);
    TIM_SelectMasterSlaveMode(TIM8, TIM_MasterSlaveMode_Enable);

    nvic.NVIC_IRQChannel                   = TIM8_CC_IRQn;
    nvic.NVIC_IRQChannelPreemptionPriority = 1;
    nvic.NVIC_IRQChannelSubPriority        = 0;
    nvic.NVIC_IRQChannelCmd                = ENABLE;
    NVIC_Init(&nvic);

    TIM_ClearITPendingBit(TIM8, TIM_IT_CC1);
    TIM_ITConfig(TIM8, TIM_IT_CC1, ENABLE);
    TIM_Cmd(TIM8, ENABLE);

    s_period_us = 0;
    s_last_ms   = 0;
    s_edges     = 0;
}

/* One rising edge per A-channel pulse. */
void TIM8_CC_IRQHandler(void)
{
    if (TIM_GetITStatus(TIM8, TIM_IT_CC1) != RESET) {
        uint32_t p  = TIM_GetCapture1(TIM8);
        uint32_t us = p * CAPTURE_TICK_US;

        /*
         * 只过滤过短周期（噪声/溢出回绕）。
         * 不能再用“新周期 < 旧周期/3”这种比例过滤：按键加速时
         * 周期会快速变小，比例过滤会连续丢弃所有新周期，导致
         * s_period_us 一直停在旧值、Capture_IsAlive() 变 false，
         * 仪表显示 0；按 RESET 清掉旧周期后才恢复。
         */
        if (us >= CAPTURE_MIN_PERIOD_US && us <= 400000U) {
            s_period_us = us;
            s_last_ms   = BoardTime_Ms();
            s_edges++;
        }
        TIM_ClearITPendingBit(TIM8, TIM_IT_CC1);
    }
}

float Capture_GetRpm(void)
{
    uint32_t period = s_period_us;

    if (period == 0) {
        return 0.0f;
    }
    return 60000000.0f / (CAPTURE_PULSES_PER_REV * (float)period);
}

uint32_t Capture_GetPeriodUs(void)
{
    return s_period_us;
}

int Capture_IsAlive(void)
{
    if (s_edges == 0) {
        return 0;
    }
    return ((uint32_t)(BoardTime_Ms() - s_last_ms) < 500U) ? 1 : 0;
}

#include "board_time.h"
#include "stm32f4xx.h"

/*
 * DWT is a free-running 32-bit cycle counter at HCLK (168 MHz here).
 * 2^32 / 168e6 ~= 25.5 s, so a 32-bit subtraction stays valid as long as
 * the caller samples the counter at least once every 25 s. Encoder/link code
 * samples it every 50 ms, which is far below that limit.
 */

void BoardTime_Init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

uint32_t BoardTime_Ms(void)
{
    return DWT->CYCCNT / (SystemCoreClock / 1000U);
}

uint32_t BoardTime_Us(void)
{
    return DWT->CYCCNT / (SystemCoreClock / 1000000U);
}

#ifndef __LINK_H__
#define __LINK_H__

#include <stdint.h>

/*
 * UART link to the GEC6818 (USART3).
 *
 * Default wiring:
 *   PB10 (USART3_TX) -> GEC6818 RX  (/dev/ttySAC2)
 *   PB11 (USART3_RX) -> GEC6818 TX
 *   GND              -> GND (mandatory)
 *   Do NOT connect 5 V to either side.
 *
 * Frame format (ASCII, checksum = XOR of every byte between '$' and '*'):
 *   F407 -> 6818 : $RPM,152.3,1,0,3*56\r\n     every 50 ms
 *                   rpm, direction, duty, flags
 *  6818 -> F407  : $SPD,150.0*41\r\n           target rpm (1..2 s)
 *                  $PWM,500*53\r\n              open-loop duty, debug
 *                  $PID,2.0,0.5*XX\r\n          tune PI gains
 *                  $STOP*18\r\n                 stop
 */

#define LINK_USART              USART3
#define LINK_USART_CLK          RCC_APB1Periph_USART3
#define LINK_GPIO               GPIOB
#define LINK_GPIO_CLK           RCC_AHB1Periph_GPIOB
#define LINK_TX_PIN             GPIO_Pin_10
#define LINK_RX_PIN             GPIO_Pin_11
#define LINK_TX_SRC             GPIO_PinSource10
#define LINK_RX_SRC             GPIO_PinSource11
#define LINK_AF                 GPIO_AF_USART3
#define LINK_BAUD               115200U

/* No valid command for this long -> target is cleared (fail-safe). */
#define LINK_CMD_TIMEOUT_MS     10000U

typedef struct {
    int32_t  target_rpm_x10;    /* target rpm * 10, signed */
    uint16_t duty;              /* 0..1000 open-loop duty */
    uint8_t  motor_en;          /* 1 = closed-loop target active */
    uint8_t  open_loop;         /* 1 = $PWM mode active */
    float    kp;                /* PI gains, tunable with $PID */
    float    ki;
    uint32_t last_cmd_ms;       /* time of last valid motion command */
    uint32_t rx_frames;         /* valid frames received */
    uint32_t rx_errors;         /* checksum / format errors */
    uint32_t tx_frames;         /* frames sent */
} link_state_t;

extern link_state_t g_link;

void Link_Init(void);
void Link_Poll(void);                                   /* call in main loop */
void Link_SendRpm(int rpm_x10, int8_t dir, int duty, uint8_t flags);
void Link_Tick(uint32_t now_ms);                        /* fail-safe timeout */

#endif

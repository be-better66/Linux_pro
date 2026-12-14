#include "link.h"
#include "board_time.h"
#include "stm32f4xx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

link_state_t g_link;

static char    s_rx[64];
static uint8_t s_rx_len;

static void link_putc(char c)
{
    while (USART_GetFlagStatus(LINK_USART, USART_FLAG_TXE) == RESET) {
        /* wait */
    }
    USART_SendData(LINK_USART, (uint16_t)c);
}

static void link_puts(const char *s)
{
    while (*s != '\0') {
        link_putc(*s++);
    }
}

static uint8_t link_xor(const char *s, uint8_t len)
{
    uint8_t x = 0;
    uint8_t i;
    for (i = 0; i < len; i++) {
        x ^= (uint8_t)s[i];
    }
    return x;
}

/* "150.0" -> 1500, "-12.3" -> -123. Returns 0 on success. */
static int parse_dec_x10(const char *s, int32_t *out)
{
    int neg = 0;
    int have = 0;
    int32_t ip = 0;
    int fp = 0;

    while (*s == ' ') {
        s++;
    }
    if (*s == '-') {
        neg = 1;
        s++;
    } else if (*s == '+') {
        s++;
    }

    while (*s >= '0' && *s <= '9') {
        ip = ip * 10 + (*s - '0');
        have = 1;
        s++;
    }
    if (*s == '.') {
        s++;
        if (*s >= '0' && *s <= '9') {
            fp = *s - '0';
            have = 1;
            s++;
        }
    }
    if (!have) {
        return -1;
    }
    *out = (ip * 10 + fp) * (neg ? -1 : 1);
    return 0;
}

static int parse_uint(const char *s, uint32_t *out)
{
    uint32_t v = 0;
    int have = 0;

    while (*s == ' ') {
        s++;
    }
    while (*s >= '0' && *s <= '9') {
        v = v * 10U + (uint32_t)(*s - '0');
        have = 1;
        s++;
    }
    if (!have) {
        return -1;
    }
    *out = v;
    return 0;
}

static void link_handle_line(char *line)
{
    char    *star;
    uint8_t  len;
    uint8_t  cs;
    int32_t  v;
    uint32_t d;

    if (line[0] != '$') {
        return;
    }
    star = strchr(line, '*');
    if (star == NULL) {
        g_link.rx_errors++;
        return;
    }

    len = (uint8_t)(star - line - 1);
    if (len == 0 || len > (sizeof(s_rx) - 4)) {
        g_link.rx_errors++;
        return;
    }

    cs = link_xor(line + 1, len);
    if ((uint8_t)strtoul(star + 1, NULL, 16) != cs) {
        g_link.rx_errors++;
        return;
    }

    g_link.rx_frames++;

    if (strncmp(line, "$SPD,", 5) == 0) {
        if (parse_dec_x10(line + 5, &v) == 0) {
            g_link.target_rpm_x10 = v;
            g_link.motor_en       = (v != 0) ? 1U : 0U;
            g_link.open_loop      = 0;
            g_link.last_cmd_ms    = BoardTime_Ms();
        }
    } else if (strncmp(line, "$PWM,", 5) == 0) {
        if (parse_uint(line + 5, &d) == 0) {
            if (d > 1000U) {
                d = 1000U;
            }
            g_link.duty        = (uint16_t)d;
            g_link.motor_en    = 0;
            g_link.open_loop   = 1;
            g_link.last_cmd_ms = BoardTime_Ms();
        }
    } else if (strncmp(line, "$PID,", 5) == 0) {
        char *comma = strchr(line + 5, ',');
        if (comma != NULL) {
            float kp;
            float ki;
            *comma = '\0';
            kp = (float)strtod(line + 5, NULL);
            ki = (float)strtod(comma + 1, NULL);
            if (kp >= 0.0f && kp <= 20.0f && ki >= 0.0f && ki <= 5.0f) {
                g_link.kp = kp;
                g_link.ki = ki;
            }
        }
    } else if (strncmp(line, "$STOP", 5) == 0) {
        g_link.target_rpm_x10 = 0;
        g_link.motor_en       = 0;
        g_link.open_loop      = 0;
        g_link.duty           = 0;
        g_link.last_cmd_ms    = BoardTime_Ms();
    }
}

void Link_Init(void)
{
    GPIO_InitTypeDef  gpio;
    USART_InitTypeDef usart;

    RCC_AHB1PeriphClockCmd(LINK_GPIO_CLK, ENABLE);
    RCC_APB1PeriphClockCmd(LINK_USART_CLK, ENABLE);

    gpio.GPIO_Pin   = LINK_TX_PIN | LINK_RX_PIN;
    gpio.GPIO_Mode  = GPIO_Mode_AF;
    gpio.GPIO_OType = GPIO_OType_PP;
    gpio.GPIO_PuPd  = GPIO_PuPd_UP;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(LINK_GPIO, &gpio);

    GPIO_PinAFConfig(LINK_GPIO, LINK_TX_SRC, LINK_AF);
    GPIO_PinAFConfig(LINK_GPIO, LINK_RX_SRC, LINK_AF);

    USART_StructInit(&usart);
    usart.USART_BaudRate            = LINK_BAUD;
    usart.USART_WordLength          = USART_WordLength_8b;
    usart.USART_StopBits            = USART_StopBits_1;
    usart.USART_Parity              = USART_Parity_No;
    usart.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    usart.USART_Mode                = USART_Mode_Rx | USART_Mode_Tx;
    USART_Init(LINK_USART, &usart);
    USART_Cmd(LINK_USART, ENABLE);

    memset(&g_link, 0, sizeof(g_link));
    g_link.kp = 2.0f;
    g_link.ki = 0.5f;
    memset(s_rx, 0, sizeof(s_rx));
    s_rx_len = 0;
}

void Link_Poll(void)
{
    while (USART_GetFlagStatus(LINK_USART, USART_FLAG_RXNE) != RESET) {
        char c = (char)USART_ReceiveData(LINK_USART);

        if (c == '\r') {
            continue;
        }
        if (c == '\n') {
            if (s_rx_len > 0) {
                s_rx[s_rx_len] = '\0';
                link_handle_line(s_rx);
                s_rx_len = 0;
            }
            continue;
        }

        if (s_rx_len == 0 && c != '$') {
            continue;                       /* resync on frame head */
        }
        if (s_rx_len < (sizeof(s_rx) - 1)) {
            s_rx[s_rx_len++] = c;
        } else {
            s_rx_len = 0;                   /* overflow: drop the frame */
        }
    }
}

void Link_SendRpm(int rpm_x10, int8_t dir, int duty, uint8_t flags)
{
    char body[48];
    char hex[4];
    int  a = (rpm_x10 < 0) ? -rpm_x10 : rpm_x10;
    const char *sign = (rpm_x10 < 0) ? "-" : "";
    uint8_t cs;

    if (duty < 0) {
        duty = 0;
    } else if (duty > 1000) {
        duty = 1000;
    }

    sprintf(body, "RPM,%s%d.%d,%d,%d,%d",
            sign, a / 10, a % 10, (int)dir, duty, (int)flags);
    cs = link_xor(body, (uint8_t)strlen(body));
    sprintf(hex, "%02X", cs);

    link_putc('$');
    link_puts(body);
    link_putc('*');
    link_puts(hex);
    link_putc('\r');
    link_putc('\n');

    g_link.tx_frames++;
}

void Link_Tick(uint32_t now_ms)
{
    if ((g_link.motor_en || g_link.open_loop) &&
        (uint32_t)(now_ms - g_link.last_cmd_ms) > LINK_CMD_TIMEOUT_MS) {
        g_link.motor_en       = 0;
        g_link.open_loop      = 0;
        g_link.target_rpm_x10 = 0;
        g_link.duty           = 0;
    }
}

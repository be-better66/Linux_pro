#ifndef __UART_H
#define __UART_H

#include "stm32f4xx.h"

void UART_Init_Config(void);
void Uart_SendByte(USART_TypeDef* USARTx,uint16_t ch);
void Uart_SendString(USART_TypeDef* USARTx,char* str);
void UART3_Config(void);

#endif

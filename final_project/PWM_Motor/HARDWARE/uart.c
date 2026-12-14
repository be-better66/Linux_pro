#include "stm32f4xx.h"
#include "uart.h"
#include "stdio.h"
void UART_Init_Config(void)
{
	
	GPIO_InitTypeDef  GPIO_InitStructure;
	
	//1. 使能发送端RX-PA10  接收端TX-PA9  ， 并且使能USART外设时钟
	RCC_AHB1PeriphClockCmd(RCC_AHB1Periph_GPIOA, ENABLE);
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_USART1,ENABLE);
	
	GPIO_InitStructure.GPIO_Pin=GPIO_Pin_9|GPIO_Pin_10; 
	GPIO_InitStructure.GPIO_Mode= GPIO_Mode_AF; 
	GPIO_InitStructure.GPIO_Speed=GPIO_High_Speed; 
	GPIO_InitStructure.GPIO_OType= GPIO_OType_PP; 
	GPIO_Init(GPIOA, &GPIO_InitStructure);
	
	//引脚复用
	GPIO_PinAFConfig(GPIOA, GPIO_PinSource10, GPIO_AF_USART1);
	GPIO_PinAFConfig(GPIOA, GPIO_PinSource9, GPIO_AF_USART1);
	
	//2. 配置串口参数
	USART_InitTypeDef USART_InitStructure;
	USART_InitStructure.USART_BaudRate = 115200; //波特率
	USART_InitStructure.USART_WordLength = USART_WordLength_8b; //数据字节位数
	USART_InitStructure.USART_StopBits = USART_StopBits_1; //停止位
	USART_InitStructure.USART_Parity = USART_Parity_No;//奇偶校验位
	USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None; //硬件线控
	USART_InitStructure.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;  
	USART_Init(USART1,&USART_InitStructure);

	//3. NVIC
	NVIC_InitTypeDef NVIC_InitStructure;
	NVIC_InitStructure.NVIC_IRQChannel = USART1_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 0x01;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0x01;
    NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&NVIC_InitStructure);
	
	
	
	//开中断--》接收数据寄存器为非空
	USART_ITConfig(USART1,USART_IT_RXNE,ENABLE);
	
	//开启串口1
	USART_Cmd(USART1,ENABLE);



}
//发送一个字符
void Uart_SendByte(USART_TypeDef* USARTx,uint16_t ch)
{
	
	USART_SendData(USARTx,ch);
	
	//等待发送数据寄存器为空
	while(USART_GetFlagStatus(USARTx,USART_FLAG_TXE)==RESET);
}



//发送字符串
void Uart_SendString(USART_TypeDef* USARTx,char* str)
{
	uint16_t k=0;
	while(*(str+k)!='\0')
	{
		Uart_SendByte(USARTx,*(str+k));
		k++;
	}
}

//重定向C库函数，使printf函数能够将数据输出串口1打印
int fputc(int ch, FILE *stream)
{
	USART_SendData(USART1,ch);
	

	while(USART_GetFlagStatus(USART1,USART_FLAG_TXE)==RESET);
	
	return ch;
	
}

void UART3_Config(void)
{
	
	GPIO_InitTypeDef  GPIO_InitStructure;
	
	//PB10-->TX	;PB11->RX
	RCC_AHB1PeriphClockCmd(RCC_AHB1Periph_GPIOB, ENABLE);
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART3,ENABLE);
	
	GPIO_InitStructure.GPIO_Pin=GPIO_Pin_10|GPIO_Pin_11; 
	GPIO_InitStructure.GPIO_Mode= GPIO_Mode_AF; 
	GPIO_InitStructure.GPIO_Speed=GPIO_High_Speed; 
	GPIO_InitStructure.GPIO_OType= GPIO_OType_PP; 
	GPIO_Init(GPIOB, &GPIO_InitStructure);
	
	//引脚复用,启用第二功能
	GPIO_PinAFConfig(GPIOB, GPIO_PinSource10, GPIO_AF_USART3);
	GPIO_PinAFConfig(GPIOB, GPIO_PinSource11, GPIO_AF_USART3);
	
	//2. 配置串口参数
	USART_InitTypeDef USART_InitStructure;
	USART_InitStructure.USART_BaudRate = 9600; //波特率
	USART_InitStructure.USART_WordLength = USART_WordLength_8b; //数据字节位数
	USART_InitStructure.USART_StopBits = USART_StopBits_1; //停止位
	USART_InitStructure.USART_Parity = USART_Parity_No;//奇偶校验位
	USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None; //硬件线控
	USART_InitStructure.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;  
	USART_Init(USART3,&USART_InitStructure);

	//3. NVIC
	NVIC_InitTypeDef NVIC_InitStructure;
	NVIC_InitStructure.NVIC_IRQChannel = USART3_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 0;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
    NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&NVIC_InitStructure);
	
	
	
	//开中断--》接收数据寄存器为非空
	USART_ITConfig(USART3,USART_IT_RXNE,ENABLE);
	
	//开启串口
	USART_Cmd(USART3,ENABLE);



}




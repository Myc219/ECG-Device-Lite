/**
  * @file    bsp_uart.h
  * @brief   UART BSP（支持 5 种接收模式：阻塞/中断/空闲/DMA/DMA空闲）
  */       

#ifndef __BSP_UART_H
#define __BSP_UART_H

#ifdef __cplusplus
extern "C" {
#endif

#include "usart.h"
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>

#define UART_RX_FIFO_SIZE   256
#define UART_DMA_BUFFER_SIZE  1024   /* DMA 循环缓冲区大小 */
#define UART_HANDLE       huart1     //fputc重定向目标

/* 发送模式（3种） */
typedef enum {
    UART_TX_BLOCKING = 0,
    UART_TX_IT,
    UART_TX_DMA,
} UART_TxMode_t;

/* 接收模式（5种） */
typedef enum {
    UART_RX_BLOCKING = 0,    /* 阻塞轮询 */
    UART_RX_IT,              /* 单字节中断 */
    UART_RX_IDLE,            /* 空闲中断（不定长帧） */
    UART_RX_DMA,             /* DMA 循环模式 */
    UART_RX_DMA_IDLE,        /* DMA + 空闲中断（终极） */
} UART_RxMode_t;

/*  应用场景              	            推荐接收模式	    推荐发送模式
    调试打印（printf）	                  BLOCKING	         BLOCKING
    简单按键/单字节指令	                     IT	              BLOCKING
    AT 指令、GPS NMEA、串口协议帧	   IDLE 或 DMA_IDLE	        DMA
    高速数据流（如日志、音频）	             DMA	            DMA
    不定长 + 高速混合	               DMA_IDLE（终极）	        DMA
*/


typedef void (*UART_DMACallback_t)(void *huart, uint8_t *data, uint16_t len);

typedef struct {
    void *huart;                  /* HAL UART 句柄 */
    UART_TxMode_t tx_mode;
    UART_RxMode_t rx_mode;
    
    /* ----- 接收 FIFO（用于 IT / IDLE 模式） ----- */
    uint8_t rx_fifo[UART_RX_FIFO_SIZE];
    volatile uint16_t rx_head;
    volatile uint16_t rx_tail;
    volatile bool rx_overflow;
    
    /* ----- DMA 循环缓冲区（用于 DMA / DMA_IDLE 模式） ----- */
    uint8_t dma_buffer[UART_DMA_BUFFER_SIZE];
    volatile uint16_t dma_last_index;   /* 上一次读取位置 */
    
    /* ----- 空闲中断帧缓存 ----- */
    uint8_t idle_frame[UART_RX_FIFO_SIZE];  /* 当前帧数据 */
    volatile uint16_t idle_frame_len;
    volatile bool idle_frame_ready;         /* 一帧完整数据到达标志 */
    
    /* ----- 回调函数（用户注册） ----- */
    void (*on_idle_frame)(void *huart, uint8_t *data, uint16_t len);  /* 帧完成回调 */
    void (*on_rx_byte)(void *huart, uint8_t byte);                    /* 单字节回调（可选） */
    UART_DMACallback_t on_dma_complete;
} UART_Handle_t;


/**
  * @brief  初始化 UART 句柄
  * @param  pHandle:   UART 句柄指针
  * @param  huart:     HAL UART 句柄
  * @param  tx_mode:   发送模式
  * @param  rx_mode:   接收模式
  */
void UART_Init(UART_Handle_t *pHandle, void *huart, 
               UART_TxMode_t tx_mode, UART_RxMode_t rx_mode);

/**
  * @brief  注册单字节回调（用于 RX_IT / RX_iDLE 模式）
  * @param  pHandle:   UART 句柄指针
  * @param  callback:  回调函数指针
  */
void UART_RegisterByteCallback(UART_Handle_t *pHandle, void (*callback)(void *huart, uint8_t byte));

/**
  * @brief  注册空闲帧回调（用于 RX_IDLE / RX_DMA_IDLE 模式）
  */
void UART_RegisterIdleCallback(UART_Handle_t *pHandle, void (*callback)(void *huart, uint8_t *data, uint16_t len));

/**
  * @brief  注册DMA回调（用于 DMA 模式）
  */
void UART_RegisterDMACompleteCallback(UART_Handle_t *p, UART_DMACallback_t callback);
/**
  * @brief  发送数据（统一接口）
  * @param  pHandle: UART 句柄指针
  * @param  pData:   数据指针
  * @param  Size:    数据长度
  * @param  timeout: 超时时间（ms）
  * @return true: 成功, false: 失败/超时
  */
bool UART_Send(UART_Handle_t *pHandle, const uint8_t *pData, uint16_t Size, uint32_t timeout);

/**
  * @brief  接收数据（统一接口）
  * @param  pHandle: UART 句柄指针
  * @param  pData:   接收缓冲区
  * @param  Size:    期望长度
  * @param  timeout: 超时时间（ms）
  * @return 实际收到的字节数
  */
uint16_t UART_Receive(UART_Handle_t *pHandle, uint8_t *pData, uint16_t Size, uint32_t timeout);

/**
  * @brief  检查是否有空闲帧到达（非阻塞查询）
  */
bool UART_IsFrameReady(UART_Handle_t *p);

/**
  * @brief  获取空闲帧数据（非阻塞）
  * @param  pHandle: UART 句柄指针
  * @param  ppData:  输出帧数据指针（指向内部缓存，只读）
  * @param  pLen:    输出帧长度
  */
void UART_GetFrame(UART_Handle_t *pHandle, const uint8_t **ppData, uint16_t *pLen);

/**
  * @brief  清空接收 FIFO
  */
void UART_Flush(UART_Handle_t *pHandle);

/**
  * @brief  查询 FIFO 中待读取的字节数
  */
uint16_t UART_Available(UART_Handle_t *pHandle);

int fputc(int ch, FILE *f);

void HAL_UART_IRQHandler_IDLE(UART_HandleTypeDef *huart);

#ifdef __cplusplus
}
#endif

#endif /* __BSP_UART_H */

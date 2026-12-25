/**
  * @file    bsp_ads1298.h
  * @brief   ADS1298 心电前端驱动 (适配 12 导联)
  */

#ifndef __BSP_ADS1298_H
#define __BSP_ADS1298_H

#ifdef __cplusplus
extern "C" {
#endif

#include "spi.h"
#include "gpio.h"
#include <stdint.h>
#include <stdbool.h>

/* 用户可自定义的硬件控制宏（与 CubeMX 的 User Label 对应） */
#define ADS_CS_LOW()    HAL_GPIO_WritePin(ADS_CS_GPIO_Port, ADS_CS_Pin, GPIO_PIN_RESET)
#define ADS_CS_HIGH()   HAL_GPIO_WritePin(ADS_CS_GPIO_Port, ADS_CS_Pin, GPIO_PIN_SET)
#define ADS_RESET_LOW() HAL_GPIO_WritePin(ADS_RESET_GPIO_Port, ADS_RESET_Pin, GPIO_PIN_RESET)
#define ADS_RESET_HIGH()HAL_GPIO_WritePin(ADS_RESET_GPIO_Port, ADS_RESET_Pin, GPIO_PIN_SET)
#define ADS_START_LOW() HAL_GPIO_WritePin(ADS_START_GPIO_Port, ADS_START_Pin, GPIO_PIN_RESET)
#define ADS_START_HIGH()HAL_GPIO_WritePin(ADS_START_GPIO_Port, ADS_START_Pin, GPIO_PIN_SET)

/* 核心数据长度定义 */
#define ADS_FRAME_SIZE  27  // 3字节状态字 + 8通道*3字节

/**
  * @brief  写单个寄存器
  * @param  reg: 寄存器地址
  * @param  val: 写入的值
  */
void ADS1298_WriteReg(uint8_t reg, uint8_t val);

/**
  * @brief  读单个寄存器
  * @param  reg: 寄存器地址
  * @return 读取的值
  */
uint8_t ADS1298_ReadReg(uint8_t reg);

/**
  * @brief  ADS1298 初始化 (包含上电延时、硬复位、写寄存器、启动转换)
  * @note   必须在 SPI 和 GPIO 初始化完成后调用
  */
void ADS1298_Init(void);

/**
  * @brief  读取 ADS1298 的 27 字节数据 (供外部中断触发调用)
  * @param  pData: 接收数据缓冲区(27字节)
  * @note   底层自动拉低 CS，启动 SPI DMA 接收，并在 DMA 回调中拉高 CS
  */
void ADS1298_ReadData_DMA(uint8_t *pData);

/**
  * @brief  开启/关闭导联脱落检测 (1Hz 轮询专用)
  * @param  enable: true 开启检测，false 关闭检测
  */
void ADS1298_LeadOff_Control(bool enable);

/**
  * @brief  开启/关闭内部测试信号 (用于链路验证)
  * @param  enable: true 开启内部方波，false 关闭(接外部电极)
  */
void ADS1298_TestSignal_Control(bool enable);

/**
  * @brief  开启/关闭 RLD 测量功能
  * @param  enable: true 开启测量, false 关闭测量
  * @param  test_ch: 当开启时，用于采回 RLD 信号的通道 (1 ~ 8)
  */
void ADS1298_RLDMeasure_Control(bool enable, uint8_t test_ch);

/**
  * @brief  RL导联脱落检测
  * @note  单次检测，全流程自动，检测结束恢复心电采集
  */
bool ADS1298_Check_RLD_Status(void);

/**
  * @brief 修改所有 8 个通道的 PGA 增益
  */
void ADS1298_SetGain(uint8_t gain);

/**
  * @brief 修改输出数据速率
  */
void ADS1298_SetSampleRate(uint8_t sps);

#ifdef __cplusplus
}
#endif

#endif /* __BSP_ADS1298_H */

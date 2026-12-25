/**
  ******************************************************************************
  * @file    Templates/Inc/main.h 
  * @author  MCD Application Team
  * @brief   Header for main.c module
  ******************************************************************************
  */

#ifndef __MAIN_H
#define __MAIN_H

#include "stm32f1xx_hal.h"

void Push_StatusFIFO(uint8_t type, uint8_t param);
void SystemClock_Config(void);
void Error_Handler(void);

#define STATUS_FIFO_SIZE 8
#define LED1_Pin GPIO_PIN_13
#define LED1_GPIO_Port GPIOC
#define ADS_CS_Pin GPIO_PIN_4
#define ADS_CS_GPIO_Port GPIOA
#define ADS_SCLK_Pin GPIO_PIN_5
#define ADS_SCLK_GPIO_Port GPIOA
#define ADS_TO_STM_Pin GPIO_PIN_6
#define ADS_TO_STM_GPIO_Port GPIOA
#define STM_TO_ADS_Pin GPIO_PIN_7
#define STM_TO_ADS_GPIO_Port GPIOA
#define ADS_DRDY_Pin GPIO_PIN_0
#define ADS_DRDY_GPIO_Port GPIOB
#define ADS_DRDY_EXTI_IRQn EXTI0_IRQn
#define ADS_RESET_Pin GPIO_PIN_1
#define ADS_RESET_GPIO_Port GPIOB
#define ADS_START_Pin GPIO_PIN_2
#define ADS_START_GPIO_Port GPIOB
#define LED3_Pin GPIO_PIN_15
#define LED3_GPIO_Port GPIOA

#endif /* __MAIN_H */

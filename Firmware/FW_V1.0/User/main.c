/**
  ******************************************************************************
  * @file    Templates/Src/main.c 
  * @author  MCD Application Team
  * @brief   Main program body
 ******************************************************************************
  */

#include "main.h"
#include "dma.h"
#include "spi.h"
#include "usart.h"
#include "gpio.h"
#include "bsp_uart.h"
#include "bsp_ads1298.h"
#include <stdbool.h>

UART_Handle_t uart_dbg;

volatile uint8_t spi_dma_buffer[27] __attribute__((aligned(4)));
volatile uint8_t uart_tx_buffer[28] __attribute__((aligned(4)));

volatile uint8_t spi_flag = 0;       // SPI数据就绪标志
volatile uint8_t uart_busy = 0;      // 串口发送忙标志

volatile uint32_t last_led_tick = 0;
volatile uint32_t last_rld_check_tick = 0;
volatile uint32_t rld_check_period = 10000;
volatile bool last_rld_state = true;

// FIFO 缓存区
volatile uint8_t status_fifo[STATUS_FIFO_SIZE][4]; 
volatile uint8_t fifo_head = 0; // 写入位置 (由产生状态的地方操作)
volatile uint8_t fifo_tail = 0; // 读取位置 (由主循环发送操作)

int main(void)
{
  HAL_Init();
 
	SystemClock_Config();

	__HAL_AFIO_REMAP_SWJ_NOJTAG();
	MX_GPIO_Init();
  MX_DMA_Init();
  MX_SPI1_Init();
  MX_USART1_UART_Init();
	
  UART_Init(&uart_dbg, &huart1, UART_TX_DMA, UART_RX_DMA_IDLE);	//UART BSP库初始化
  ADS1298_Init();  //ADS1298 初始化
  ADS1298_TestSignal_Control(true);
	
  while (1)
  {
		// 1：优先发送状态帧
    if (fifo_head != fifo_tail && uart_busy == 0) 
    {
        uart_busy = 1; // 锁定串口
        // 将当前 tail 指向的 4 字节数据通过 BSP 库的 DMA 发出去
        UART_Send(&uart_dbg, (uint8_t *)status_fifo[fifo_tail], 4, 0);
        // 移动尾指针，准备下一次读取
        fifo_tail = (fifo_tail + 1) % STATUS_FIFO_SIZE;
    }
		
		// 2.发送心电数据
    if (spi_flag == 1 && uart_busy == 0) 
    {
      uint16_t checksum = 0;
      // 拷贝 27 字节并计算校验字节（截断低 8 位）
      for (int i = 0; i < 27; i++) 
			{
        uart_tx_buffer[i] = spi_dma_buffer[i];
        checksum += spi_dma_buffer[i];
      }
      uart_tx_buffer[27] = (uint8_t)(checksum & 0xFF); 
      spi_flag = 0;      // 清除 SPI 标志
      uart_busy = 1;     // 锁定串口
			// 启动 UART DMA 发送 28 字节
      UART_Send(&uart_dbg, (uint8_t *)uart_tx_buffer, 28, 0);
    }
    
		//3.处理上位机指令
    if (UART_IsFrameReady(&uart_dbg)) 
		{
      const uint8_t *pRxData;
      uint16_t rxLen;
      UART_GetFrame(&uart_dbg, &pRxData, &rxLen);
      if (rxLen == 4 && pRxData[0] == 0xAA && pRxData[3] == 0x55) 
			{
        uint8_t cmd = pRxData[1];
        uint8_t data = pRxData[2];
        bool success = true;
				Push_StatusFIFO(0x02, 0x20); 
        switch (cmd) 
				{
            case 0x01: ADS1298_TestSignal_Control(data > 0); break;
            case 0x02: ADS1298_LeadOff_Control(data > 0);break;
            case 0x03: ADS1298_Init(); break;
            case 0x04: ADS1298_SetGain(data); break;
            case 0x05: ADS1298_SetSampleRate(data); break;
            default: success = false; break; 
        }
				Push_StatusFIFO(0x02, 0x21); 
        if (success) 
				{
            Push_StatusFIFO(0x01, cmd); // 应答：回显成功执行的操作码
        } 
				else 
				{
            Push_StatusFIFO(0x01, 0x00); // 应答：NACK（失败）
        }
      }
			else
			{
				  Push_StatusFIFO(0x01, 0x00); // 应答：NACK（失败）
			}
    }
		//4.RL导联脱落检测
		if (HAL_GetTick() - last_rld_check_tick >= rld_check_period) 
    {
      last_rld_check_tick = HAL_GetTick();
      // 执行检测
			Push_StatusFIFO(0x02, 0x20); 
      bool current_rld_state = ADS1298_Check_RLD_Status();
			Push_StatusFIFO(0x02, 0x21); 
      if (current_rld_state != last_rld_state) 
			{
        if (current_rld_state == false) 
				{
          Push_StatusFIFO(0x02, 0x10); // 脱落报警
			    rld_check_period = 2000;
        } 
				else 
				{
          Push_StatusFIFO(0x02, 0x11); // 恢复报警
	        rld_check_period = 10000;
        }
        last_rld_state = current_rld_state;
      }
    }

		//5.心跳指示LED
		if (HAL_GetTick() - last_led_tick >= 1000) 
    {
      last_led_tick = HAL_GetTick();
		  HAL_GPIO_TogglePin(GPIOC,LED1_Pin);
		  HAL_GPIO_TogglePin(GPIOA,LED3_Pin);
		}
	}
}


/**
  * @brief  将状态帧压入 FIFO 
  * @param  type: 帧类型 (0x01 应答, 0x02 主动上报)
  * @param  param: 参数
  */
void Push_StatusFIFO(uint8_t type, uint8_t param)
{
    uint8_t next_head = (fifo_head + 1) % STATUS_FIFO_SIZE;
    // 队列未满才允许写入
    if (next_head != fifo_tail) 
		{
        status_fifo[fifo_head][0] = 0xAA;
        status_fifo[fifo_head][1] = type;
        status_fifo[fifo_head][2] = param;
        status_fifo[fifo_head][3] = 0x55;
        fifo_head = next_head; 
    }
}

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
  if (GPIO_Pin == ADS_DRDY_Pin) 
  {
    uint32_t timeout = 1000;
    while (hspi1.State != HAL_SPI_STATE_READY && timeout--) {
    }
    for(volatile uint32_t i = 0; i < 50; i++); // 延时约 2~3µs 避开更新窗口
    if (hspi1.State == HAL_SPI_STATE_READY) {
        ADS1298_ReadData_DMA((uint8_t *)spi_dma_buffer); 
    } else {
        ADS_CS_HIGH();
    }
  }
}

void HAL_SPI_RxCpltCallback(SPI_HandleTypeDef *hspi)
{
    if (hspi->Instance == SPI1)
		{
			  ADS_CS_HIGH(); 
        if (spi_flag == 0) 
		    { 
            spi_flag = 1;
        }
	  }
}


void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART1)
		{
        uart_busy = 0;
    }
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL6;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_1) != HAL_OK)
  {
    Error_Handler();
  }
}

void Error_Handler(void)
{
    /* 可以在这里添加调试信息，如点亮LED、打印错误码等 */
    while (1) {}
}

#ifdef  USE_FULL_ASSERT

/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t* file, uint32_t line)
{ 
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */

  /* Infinite loop */
  while (1)
  {
  }
}
#endif

/**
  * @}
  */

/**
  * @}
  */

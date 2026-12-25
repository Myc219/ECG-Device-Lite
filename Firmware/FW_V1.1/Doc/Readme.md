# 固件 V1.1

## 硬件平台
- MCU：STM32F103C8T6（Cortex-M3，64KB Flash）
- 心电前端：ADS1298
- 通信：USART1（500000bps，DMA 收发）

## 软件结构
- `User/`
  - `main.c/h`：主循环、状态帧 FIFO、指令解析、RLD 检测
  - `bsp_ads1298.c/h`：ADS1298 驱动（SPI DMA 读 27 字节，含 DRDY 中断保护）
  - `bsp_uart.c/h`：UART BSP（支持阻塞/IT/IDLE/DMA/DMA_IDLE）
  - `gpio.c/h`、`spi.c/h`、`dma.c/h`、`usart.c/h`：外设初始化
  - `stm32f1xx_hal_conf.h`、`stm32f1xx_it.c/h`、`stm32f1xx_hal_msp.c`、`system_stm32f1xx.c`
- `Libraries/`
  - `CMSIS/`：内核及 STM32F1 设备头文件
  - `STM32F1xx_HAL_Driver/`：HAL 驱动

## 主要功能
- 8 通道心电数据转发，500SPS
- SPI DMA 读取 27 字节，双缓冲防撕裂
- UART DMA 上传 28 字节（27 数据 + 1 校验）
- 上位机指令控制：测试信号、导联脱落、重新初始化、增益、采样率
- RLD 导联脱落周期检测（默认 10s，脱落时 2s）
- 状态 FIFO 容量提升至 8

## V1.1 相对 V1.0 的改进
1. **SPI 双缓冲**：`spi_dma_buffer[2][27]`，DMA 与主循环拷贝分离，杜绝撕裂帧
2. **发送失败处理**：`UART_Send` 返回值检查，失败解锁并上报丢帧（0x02, 0x30）
3. **指令帧本地拷贝**：`memcpy` 到 `cmd_frame`，防止 `idle_frame` 被覆盖
4. **串口错误恢复**：新增 `HAL_UART_ErrorCallback`，清 ORE、解除 `uart_busy`、恢复 RX DMA，上报 0x02, 0x31
5. **DRDY 中断保护**：重配置期间禁用 EXTI0，避免 SPI 业务被打断
6. **默认关闭测试信号**：启动后接外部电极
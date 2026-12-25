# 固件 V1.0

## 硬件平台
- MCU：STM32F103C8T6（Cortex-M3，64KB Flash）
- 心电前端：ADS1298
- 通信：USART1（500000bps，DMA 收发）

## 软件结构
- `User/`
  - `main.c/h`：主循环、状态帧 FIFO、指令解析、RLD 检测
  - `bsp_ads1298.c/h`：ADS1298 驱动（SPI DMA 读 27 字节）
  - `bsp_uart.c/h`：UART BSP（支持阻塞/IT/IDLE/DMA/DMA_IDLE）
  - `gpio.c/h`、`spi.c/h`、`dma.c/h`、`usart.c/h`：CubeMX 外设初始化
  - `stm32f1xx_hal_conf.h`、`stm32f1xx_it.c/h`、`stm32f1xx_hal_msp.c`、`system_stm32f1xx.c`
- `Libraries/`
  - `CMSIS/`：内核及 STM32F1 设备头文件
  - `STM32F1xx_HAL_Driver/`：HAL 驱动

## 主要功能
- 8 通道心电数据转发，500SPS
- SPI DMA 读取 27 字节（3 字节状态 + 8×3 字节）
- UART DMA 上传 28 字节（27 数据 + 1 校验）
- 上位机指令控制：测试信号、导联脱落、重新初始化、增益、采样率
- RLD 导联脱落周期检测（默认 10s，脱落时 2s）
- 心跳 LED 指示

## 已知限制
- SPI 采用单缓冲，DMA 写入与主循环拷贝存在撕裂帧风险
- UART_Send 未检查返回值，发送失败可能导致 `uart_busy` 锁死
- 上位机指令直接解析 `idle_frame`，存在被后续帧覆盖风险
- 无串口错误恢复机制
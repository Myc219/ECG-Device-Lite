# 版本修订说明

## 目录结构
- `FW_V1.0/`
- `FW_V1.1/`

## 修订记录

### V1.1 (基于 V1.0)
- **main.h**
  - `STATUS_FIFO_SIZE`：5 → 8
- **main.c**
  - 新增 SPI 双缓冲（`spi_dma_buffer[2][27]`、`spi_ready_sel`、`spi_dma_sel`、`spi_seq`）
  - `UART_Send` 返回值检查：状态帧失败不移动 `fifo_tail`；心电帧失败解锁并上报 0x02,0x30
  - 上位机指令本地 `memcpy`，防 `idle_frame` 覆盖
  - 新增 `HAL_UART_ErrorCallback`：清 ORE、解锁、恢复 RX DMA，上报 0x02,0x31
  - 默认不开启内部测试信号
  - DRDY 回调简化，依赖 `bsp_ads1298.c` 内部 CS 释放保护
- **bsp_ads1298.c**
  - 新增 DRDY 中断禁用/使能保护（`ADS_DRDY_IRQ_Disable/Enable`）
  - 初始化默认开启导联脱落检测（LOFF_SENSP=0xFF, LOFF_SENSN=0x01）
  - `ADS1298_ReadData_DMA` 忙或启动失败时释放 CS

## 兼容性
- 硬件平台、引脚定义、通信协议与 V1.0 完全兼容
- 上位机指令集不变（0x01~0x05）
- 新增状态上报码：0x02/0x30（发送失败丢帧）、0x02/0x31（串口错误恢复）
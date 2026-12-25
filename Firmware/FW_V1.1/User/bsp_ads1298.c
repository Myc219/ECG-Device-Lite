/**
  * @file    bsp_ads1298.c
  * @brief   ADS1298 驱动实现
  */

#include "bsp_ads1298.h"
#include <string.h>

extern SPI_HandleTypeDef hspi1; // 确保 SPI 句柄可见

/* 芯片指令定义 */
#define CMD_WAKEUP  0x02
#define CMD_STANDBY 0x04
#define CMD_RESET   0x06
#define CMD_START   0x08
#define CMD_STOP    0x0A
#define CMD_RDATAC  0x10
#define CMD_SDATAC  0x11
#define CMD_RREG    0x20
#define CMD_WREG    0x40

/* DRDY 中断保护：运行中重配置期间禁止 EXTI 打断 SPI 事务
 * 原理：START 引脚全程为高时，SDATAC 期间 DRDY 仍按数据速率翻转，
 *       若 EXTI 在寄存器写入间隙启动 DMA 读，会拉低 CS ~72us 并
 *       导致写寄存器/命令丢失，芯片可能永久停转 */
static void ADS_DRDY_IRQ_Disable(void)
{
    HAL_NVIC_DisableIRQ(EXTI0_IRQn);
    __HAL_GPIO_EXTI_CLEAR_IT(ADS_DRDY_Pin); // 清挂起，防止使能后触发过期中断
}

static void ADS_DRDY_IRQ_Enable(void)
{
    __HAL_GPIO_EXTI_CLEAR_IT(ADS_DRDY_Pin);
    HAL_NVIC_EnableIRQ(EXTI0_IRQn);
}

/* 发送单字节命令 */
static void ADS_SendCmd(uint8_t cmd)
{
    ADS_CS_LOW();
    HAL_SPI_Transmit(&hspi1, &cmd, 1, 100);
    ADS_CS_HIGH();
    for(volatile uint32_t i = 0; i < 50; i++);//2~3us,时序要求
}

/* 写寄存器 */
void ADS1298_WriteReg(uint8_t reg, uint8_t val)
{
    uint8_t buf[3];
    buf[0] = CMD_WREG | reg; // 0x40 | 地址
    buf[1] = 0x00;           // 写入1个寄存器
    buf[2] = val;            // 数据

    ADS_CS_LOW();
    HAL_SPI_Transmit(&hspi1, buf, 3, 100);
    ADS_CS_HIGH();
    for(volatile uint32_t i = 0; i < 50; i++);
}

uint8_t ADS1298_ReadReg(uint8_t reg)
{
    uint8_t tx_buf[3] = {CMD_RREG | reg, 0x00, 0x00}; // 发3个字节：命令+数量+空字节(用于提供时钟)
    uint8_t rx_buf[3] = {0};                          // 接收缓冲区

    ADS_CS_LOW();
    // 全双工收发：发 tx_buf 的同时，收 rx_buf
    HAL_SPI_TransmitReceive(&hspi1, tx_buf, rx_buf, 3, 100);
    ADS_CS_HIGH();
    for(volatile uint32_t i = 0; i < 50; i++);
    // rx_buf[0] 是发命令时收到的无效数据
    // rx_buf[1] 是发数量(0x00)时收到的无效数据
    // rx_buf[2] 才是真正的寄存器值
    return rx_buf[2];
}

/* 初始化寄存器列表 (12导联 500SPS 标准配置) */
//0x01~0x11共17个
static const uint8_t init_regs_1[] = {
    0xC6, // CONFIG1: HR模式, 外部时钟, 500SPS
    0x00, // CONFIG2: 内部测试关, WCT_CHOP=0
    0xCC, // CONFIG3: 内部基准2.4V, 开启RLD
    0x03, // LOFF: 6nA, DC检测
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // CH1~CH8: 增益6, 正常输入
    0x03, // RLD_SENSP: 通道1,2正极 (LA, LL)
    0x01, // RLD_SENSN: 通道1,2负极 (RA)
    0xFF, // LOFF_SENSP: 默认开脱落检测
    0x01, // LOFF_SENSN: 默认开脱落检测
    0x00, // LOFF_FLIP
};
//0x14~0x19共6个
static const uint8_t init_regs_2[] = {
    0x0F, // GPIO: 全部输入
    0x00, // PACE: 关闭起搏检测
    0x20, // RESP: 关闭呼吸
    0x02, // CONFIG4: 启用导联脱落比较器
    0x09, // WCT1: WCTA=通道1负极(RA), 上电
    0xC2  // WCT2: WCTB=通道1正极(LA), WCTC=通道2正极(LL), 上电
};

/* ADS1298 初始化 */
void ADS1298_Init(void)
{
    ADS_DRDY_IRQ_Disable(); // 防止初始化期间 DRDY 中断打断 SPI 事务

    // 1. CS 和 RESET 初始拉高，等待 VCAP1 充电
    ADS_CS_HIGH();
    ADS_RESET_HIGH();
    HAL_Delay(500); // 上电时序

    // 2. 硬件复位
    ADS_RESET_LOW();
    HAL_Delay(2);
    ADS_RESET_HIGH();
    HAL_Delay(10); // 等待内部复位完成

    // 3. 发送 SDATAC 命令，停止连续读取以配置寄存器
    ADS_SendCmd(CMD_SDATAC);

    // 4. 连续写入寄存器 (使用多字节写入指令)
    ADS_CS_LOW();
    uint8_t cmd1 = CMD_WREG | 0x01;
    uint8_t num1 = sizeof(init_regs_1) - 1; // 17 - 1 = 16 (0x10)
    HAL_SPI_Transmit(&hspi1, &cmd1, 1, 100);
    HAL_SPI_Transmit(&hspi1, &num1, 1, 100);
    HAL_SPI_Transmit(&hspi1, (uint8_t*)init_regs_1, sizeof(init_regs_1), 100);
    ADS_CS_HIGH();
    HAL_Delay(1);
    ADS_CS_LOW();
    uint8_t cmd2 = CMD_WREG | 0x14;
    uint8_t num2 = sizeof(init_regs_2) - 1; // 6 - 1 = 5
    HAL_SPI_Transmit(&hspi1, &cmd2, 1, 100);
    HAL_SPI_Transmit(&hspi1, &num2, 1, 100);
    HAL_SPI_Transmit(&hspi1, (uint8_t*)init_regs_2, sizeof(init_regs_2), 100);
    ADS_CS_HIGH();

    // 5. 拉高 START 引脚并发送 START 命令，开始转换
    ADS_START_HIGH();
    HAL_Delay(1); // 等待芯片启动稳定
    ADS_SendCmd(CMD_START);

    // 6. 发送 RDATAC 命令，进入连续读取模式
    ADS_SendCmd(CMD_RDATAC);

    ADS_DRDY_IRQ_Enable();
}

/* 启动 SPI DMA 读 27 字节 (由 DRDY 外部中断调用) */
void ADS1298_ReadData_DMA(uint8_t *pData)
{
	  if (hspi1.State != HAL_SPI_STATE_READY)
	  {
			ADS_CS_HIGH();
      return;
    }
    ADS_CS_LOW();
    // 启动失败必须释放 CS，否则会永久拉低导致链路卡死
    if (HAL_SPI_Receive_DMA(&hspi1, pData, ADS_FRAME_SIZE) != HAL_OK)
    {
        ADS_CS_HIGH();
    }
}

/* 开启/关闭导联脱落检测 */
void ADS1298_LeadOff_Control(bool enable)
{
    ADS_DRDY_IRQ_Disable();
    ADS_SendCmd(CMD_SDATAC);
    // 开启或关闭正极/负极脱落检测
    ADS1298_WriteReg(0x0F, enable ? 0xFF : 0x00); // LOFF_SENSP
    ADS1298_WriteReg(0x10, enable ? 0x01 : 0x00); // LOFF_SENSN (只开 RA)
    ADS_SendCmd(CMD_START);
    ADS_SendCmd(CMD_RDATAC);
    ADS_DRDY_IRQ_Enable();
}

/* 开启/关闭内部测试信号 */
void ADS1298_TestSignal_Control(bool enable)
{
    ADS_DRDY_IRQ_Disable();
    ADS_SendCmd(CMD_SDATAC);
    // 处理 CONFIG2 寄存器 (修改 Bit 4: INT_TEST)
    uint8_t current_config2 = ADS1298_ReadReg(0x02);
    if (enable) {
        current_config2 |= 0x10;  // 将 Bit 4 置 1
    } else {
        current_config2 &= ~0x10; // 将 Bit 4 清 0
    }
    ADS1298_WriteReg(0x02, current_config2);
    // 处理 CHnSET 寄存器 (修改 Bit 2:0: MUX)
    for (uint8_t ch = 0x05; ch <= 0x0C; ch++) {
        uint8_t current_ch = ADS1298_ReadReg(ch);
        if (enable) {
            // 掩码：保留高5位(增益/PD)，将低3位(MUX)设为 101
            current_ch = (current_ch & 0xF8) | 0x05;
        } else {
            // 掩码：保留高5位，将低3位(MUX)恢复为 000 (正常电极)
            current_ch = (current_ch & 0xF8) | 0x00;
        }
        ADS1298_WriteReg(ch, current_ch);
    }
    ADS_SendCmd(CMD_START);  // 重启转换
    ADS_SendCmd(CMD_RDATAC); // 恢复连续读取
    ADS_DRDY_IRQ_Enable();
}

/*开启/关闭 RLD 测量功能 */
void ADS1298_RLDMeasure_Control(bool enable, uint8_t test_ch)
{
    if (test_ch < 1 || test_ch > 8) return; // 参数保护
    ADS_DRDY_IRQ_Disable();
    ADS_SendCmd(CMD_SDATAC); // 进入配置模式
    // 配置 CONFIG3 的 RLD_MEAS 位 (Bit 4)
    uint8_t current_config3 = ADS1298_ReadReg(0x03);
    if (enable) {
        current_config3 |= 0x10;  // Bit 4 置 1
    } else {
        current_config3 &= ~0x10; // Bit 4 清 0
    }
    ADS1298_WriteReg(0x03, current_config3);
    // 配置目标通道的 MUX (Bit 2:0)
    // CHnSET 地址从 0x05 (CH1) 开始
    uint8_t ch_reg = 0x04 + test_ch;
    uint8_t current_ch = ADS1298_ReadReg(ch_reg);
    if (enable) {
        // 将该通道 MUX 设为 010 (与 RLD_MEAS 结合进行 RLD 测量)
        // 使用掩码 0xF8 保留高 5 位（增益、PD等），低 3 位填 010
        current_ch = (current_ch & 0xF8) | 0x02;
    } else {
        // 恢复为正常电极输入 (MUX = 000)
        current_ch = (current_ch & 0xF8) | 0x00;
    }
    ADS1298_WriteReg(ch_reg, current_ch);
    ADS_SendCmd(CMD_START);  // 重启转换
    ADS_SendCmd(CMD_RDATAC); // 恢复连续读取
    ADS_DRDY_IRQ_Enable();
}

/* RL导联脱落检测 */
bool ADS1298_Check_RLD_Status(void)
{
    bool is_connected = true;
    ADS_DRDY_IRQ_Disable();
    ADS_SendCmd(CMD_SDATAC);
    // 切断 RLD 驱动并开启感应 (CONFIG3 = 0xCA)
    ADS1298_WriteReg(0x03, 0xCA);
    // 等待内部比较器和电路建立稳定
    HAL_Delay(5);
    // 读取当前状态
    uint8_t config3_val = ADS1298_ReadReg(0x03);
    // 检查 Bit 0 (RLD_STAT)，0 代表连接，1 代表脱落
    if (config3_val & 0x01) {
        is_connected = false; // 脱落
    }
    // 5恢复RLD驱动 (CONFIG3 = 0xCC)
    ADS1298_WriteReg(0x03, 0xCC);
    ADS_SendCmd(CMD_START);
    ADS_SendCmd(CMD_RDATAC);
    ADS_DRDY_IRQ_Enable();
    return is_connected;
}

/*修改所有 8 个通道的 PGA 增益 */
void ADS1298_SetGain(uint8_t gain)
{
    uint8_t gain_code;
    switch (gain) {
        case 1:  gain_code = 0x10; break;
        case 2:  gain_code = 0x20; break;
        case 3:  gain_code = 0x30; break;
        case 4:  gain_code = 0x40; break;
        case 0:  gain_code = 0x00; break;
        case 5:  gain_code = 0x50; break;
        case 6: gain_code = 0x60; break;
        default: return;
    }
    ADS_DRDY_IRQ_Disable();
    ADS_SendCmd(CMD_SDATAC);
    for (uint8_t ch = 0x05; ch <= 0x0C; ch++) {
        uint8_t current_val = ADS1298_ReadReg(ch);
        // 掩码：清空 Bit 6:4 (与 ~0x70 按位与)，然后填入新增益 (按位或)
        uint8_t new_val = (current_val & ~0x70) | gain_code;
        ADS1298_WriteReg(ch, new_val);
    }
    ADS_SendCmd(CMD_START);
    ADS_SendCmd(CMD_RDATAC);
    ADS_DRDY_IRQ_Enable();
}

/*修改输出数据速率 */
void ADS1298_SetSampleRate(uint8_t sps)
{
    uint8_t dr_code;
    if (sps == 0) {
        dr_code = 0x06; // 110 = 500 SPS
    } else if (sps == 1) {
        dr_code = 0x05; // 101 = 1k SPS
    } else {
        return;
    }
    ADS_DRDY_IRQ_Disable();
    ADS_SendCmd(CMD_SDATAC);
    uint8_t current_config1 = ADS1298_ReadReg(0x01);
    // 掩码:清空低3位(与 ~0x07)，填入新的采样率代码
    uint8_t new_config1 = (current_config1 & ~0x07) | dr_code;
    ADS1298_WriteReg(0x01, new_config1);
    ADS_SendCmd(CMD_START);
    ADS_SendCmd(CMD_RDATAC);
    ADS_DRDY_IRQ_Enable();
}

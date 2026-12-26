# 共模抑制比测试方法

## 测试目的
测量 ADS1298 在注入 50Hz 共模电压条件下，单通道的共模抑制比（CMRR，dB）。

## 测试条件
- 固件：500SPS，增益 6，VREF 2.4V
- 串口：COM12，500000bps
- 信号源：50Hz、1Vpp 共模信号，加到目标通道 INxP 与 INxN
- 内部测试信号：关闭

## 步骤
1. 确认下位机正常运行。
2. 修改 cmrr_test.py 配置区：
   - COM_PORT：实际串口号
   - TARGET_CHANNEL：待测通道（1~8）
   - DURATION：采样时长（默认 5s）
   - INJECTED_VCM_PP_MV：与实际注入共模峰峰值一致（默认 1000.0）
3. 将 50Hz 共模信号同时接入目标通道正负输入端。
4. 运行脚本：python cmrr_test_1.0.py
5. 记录输出：输出残余 50Hz 峰峰值、折算输入端峰峰值、CMRR（dB）

## 计算原理
- 去直流后 FFT，取 49~51Hz 最大振幅 ×2 得输出峰峰值
- 折算输入：Vin_pp = Vout_pp / 6
- CMRR = 20 * log10(Vcm_pp / Vin_pp)

## 注意事项
- INJECTED_VCM_PP_MV 必须与实际信号源一致，否则 CMRR 错误
- 信号源频率应稳定在 50Hz；注意屏蔽与接地
- 确认共模信号同时加到 INxP/INxN，而非差模
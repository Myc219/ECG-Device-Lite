import serial
import struct
import numpy as np
import matplotlib

# 强制指定图形后端，解决只弹小窗口的问题
matplotlib.use('TkAgg')
import matplotlib.pyplot as plt
from collections import deque

# ================= 配置区 =================
COM_PORT = 'COM12'      # 修改为实际串口号
BAUD_RATE = 500000      # 波特率
CHANNELS = 8            # 通道数
PLOT_WINDOW = 200       # 屏幕上显示的采样点数量 (滚动窗口)
# ==========================================

try:
    ser = serial.Serial(COM_PORT, BAUD_RATE, timeout=0.1)
    print(f"成功连接到 {COM_PORT}，波特率 {BAUD_RATE}")
except Exception as e:
    print(f"串口打开失败: {e}")
    print("请检查串口号是否正确，或者串口是否被串口助手占用！")
    exit()

# 初始化 8 个通道的数据队列（用于滚动显示）
data_buffers = [deque([0]*PLOT_WINDOW, maxlen=PLOT_WINDOW) for _ in range(CHANNELS)]

# 初始化绘图窗口，尺寸设为 12x10
plt.ion() # 开启交互模式
fig, axes = plt.subplots(CHANNELS, 1, figsize=(12, 10), sharex=True)
fig.suptitle('ADS1298 8-Channel Data (Real-time)', fontsize=16)

lines = []
for i in range(CHANNELS):
    line, = axes[i].plot(range(PLOT_WINDOW), data_buffers[i], lw=1, color='#1f77b4')
    lines.append(line)
    axes[i].set_ylabel(f'CH{i+1}')
    axes[i].grid(True, alpha=0.3)
    # 初始 Y 轴范围设为 24位 ADC 理论范围
    axes[i].set_ylim(-8388608, 8388607) 

# 缓存区，用于拼包
rx_buffer = bytearray()
packet_count = 0
error_count = 0

def checksum_calc(data):
    """计算 27 字节的累加和，截断为 uint8"""
    return sum(data) & 0xFF

# 第一次刷新图窗，防止假死
plt.pause(0.1)

while True:
    try:
        # 1. 读取串口数据
        if ser.in_waiting > 0:
            rx_buffer.extend(ser.read(ser.in_waiting))
        
        # 2. 滑动窗口寻找帧头并解析
        while len(rx_buffer) >= 28:
            # 寻找状态字的高 4 位 (1100)，即 0xC0 ~ 0xCF
            if (rx_buffer[0] & 0xF0) == 0xC0:
                frame = rx_buffer[:28]
                checksum = frame[27]
                calc_sum = checksum_calc(frame[:27])
                
                if checksum == calc_sum:
                    # 校验通过，解析 8 个通道的 24 位数据（跳过前 3 字节状态字）
                    for i in range(CHANNELS):
                        offset = 3 + i * 3
                        # 拼装 24 位有符号数
                        val = (frame[offset] << 16) | (frame[offset+1] << 8) | frame[offset+2]
                        if val & 0x800000: # 负数补码转原码
                            val -= 0x1000000
                        
                        data_buffers[i].append(val)
                    
                    packet_count += 1
                    rx_buffer = rx_buffer[28:] # 移除已处理的数据
                else:
                    # 校验失败，滑动 1 字节
                    error_count += 1
                    rx_buffer = rx_buffer[1:]
            else:
                # 没找到帧头，滑动 1 字节
                rx_buffer = rx_buffer[1:]
        
        # 3. 刷新波形图（无论有没有收到完整帧，都保持刷新）
        if packet_count > 0 and packet_count % 5 == 0:
            for i in range(CHANNELS):
                lines[i].set_ydata(data_buffers[i])
                
                # 动态调整 Y 轴范围（自适应波形幅度）
                max_val = max(data_buffers[i])
                min_val = min(data_buffers[i])
                if max_val > min_val:
                    padding = (max_val - min_val) * 0.1
                    axes[i].set_ylim(min_val - padding, max_val + padding)
            
            print(f"\r接收: {packet_count} 包 | 错位丢弃: {error_count} 包", end="")
        
        # 无论是否有数据，强制刷新 GUI，防止窗口卡死变白
        plt.pause(0.01)
            
    except KeyboardInterrupt:
        print("\n用户终止程序")
        break
    except Exception as e:
        print(f"\n发生错误: {e}")
        continue

if ser.is_open:
    ser.close()
plt.ioff()
plt.close()
print("程序结束")
import serial
import numpy as np
import sys

# ================= 配置区 =================
COM_PORT = 'COM12'      # 串口号
BAUD_RATE = 500000      # 波特率
TEST_CHANNEL = 1       # 1 对应 CH1(IN1P/N), 2 对应 CH2, 依此类推！
DURATION = 10           # 测试时长 10 秒 (500SPS * 10 = 5000 帧)

# 换算系数 (1 LSB 对应的微伏数)
VREF = 2.4
GAIN = 6
LSB_TO_UV = (VREF / GAIN) / (2**23) * 1000000  # 约等于 0.04768 uV
# ==========================================

print(f"开始采集通道 {TEST_CHANNEL}，时长 {DURATION} 秒...")
print(" 请确保输入端已短接，且已关闭内部测试信号！")

try:
    ser = serial.Serial(COM_PORT, BAUD_RATE, timeout=2)
except Exception as e:
    print(f"串口打开失败: {e}")
    sys.exit()

rx_buffer = bytearray()
target_samples = 500 * DURATION
data_buffer = []

def checksum_calc(data):
    return sum(data) & 0xFF

while len(data_buffer) < target_samples:
    try:
        if ser.in_waiting > 0:
            rx_buffer.extend(ser.read(ser.in_waiting))
            
        while len(rx_buffer) >= 28:
            if (rx_buffer[0] & 0xF0) == 0xC0:
                frame = rx_buffer[:28]
                if checksum_calc(frame[:27]) == frame[27]:
                    # 解析目标通道
                    offset = 3 + (TEST_CHANNEL - 1) * 3
                    val = (frame[offset] << 16) | (frame[offset+1] << 8) | frame[offset+2]
                    if val & 0x800000: val -= 0x1000000
                    
                    data_buffer.append(val)
                    rx_buffer = rx_buffer[28:]
                else:
                    rx_buffer = rx_buffer[1:]
            else:
                rx_buffer = rx_buffer[1:]
    except KeyboardInterrupt:
        print("\n提前终止")
        sys.exit()
    except Exception:
        pass # 忽略偶尔的串口超时错误

ser.close()

# ================= 计算与打印 =================
# 转为 numpy 数组，减去直流偏置，换算成微伏
raw_data = np.array(data_buffer)
ac_data_uv = (raw_data - np.mean(raw_data)) * LSB_TO_UV

v_pp = np.max(ac_data_uv) - np.min(ac_data_uv)
v_rms = np.sqrt(np.mean(ac_data_uv**2))

print("-" * 40)
print(f" 通道 {TEST_CHANNEL} 测试结果：")
print(f" 峰峰值 (Vpp) : {v_pp:.2f} µV")
print(f" 有效值 (RMS) : {v_rms:.2f} µV")
print("-" * 40)
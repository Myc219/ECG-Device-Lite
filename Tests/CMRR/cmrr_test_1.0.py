import serial
import numpy as np
import sys

# ================= 配置区 =================
COM_PORT = 'COM12'      
BAUD_RATE = 500000      
FS = 500                # 采样率
TARGET_CHANNEL = 2      # 测通道1填1，测通道2填2!
DURATION = 5            # 采样 5 秒 (2500个点)

# 根据你的描述：峰峰值 1V
INJECTED_VCM_PP_MV = 1000.0  
# ==========================================

LSB_TO_UV = (2.4 / 6) / (2**23) * 1000000 
TARGET_SAMPLES = FS * DURATION

try:
    ser = serial.Serial(COM_PORT, BAUD_RATE, timeout=1)
    print(f"成功连接 {COM_PORT}，开始采集通道 {TARGET_CHANNEL} 数据...")
except Exception as e:
    print(f"串口打开失败: {e}")
    sys.exit()

rx_buffer = bytearray()
data_buffer = []

def checksum_calc(data):
    return sum(data) & 0xFF

print("采集中，请保持信号源稳定...")

while len(data_buffer) < TARGET_SAMPLES:
    try:
        if ser.in_waiting > 0:
            rx_buffer.extend(ser.read(ser.in_waiting))
            
        while len(rx_buffer) >= 28:
            if (rx_buffer[0] & 0xF0) == 0xC0:
                frame = rx_buffer[:28]
                if checksum_calc(frame[:27]) == frame[27]:
                    offset = 3 + (TARGET_CHANNEL - 1) * 3
                    val = (frame[offset] << 16) | (frame[offset+1] << 8) | frame[offset+2]
                    if val & 0x800000: val -= 0x1000000
                    
                    data_buffer.append(val)
                    rx_buffer = rx_buffer[28:]
                else:
                    rx_buffer = rx_buffer[1:]
            else:
                rx_buffer = rx_buffer[1:]
    except KeyboardInterrupt:
        print("\n用户中止")
        sys.exit()
    except Exception:
        pass

ser.close()

# ================= 频域分析 =================
raw_uv = np.array(data_buffer) * LSB_TO_UV
ac_uv = raw_uv - np.mean(raw_uv) # 去除 1V 直流偏置带来的影响

n = len(ac_uv)
freqs = np.fft.fftfreq(n, 1/FS)
fft_vals = np.abs(np.fft.fft(ac_uv)) / n * 2  # 真实振幅 (峰值)

# 寻找 50Hz 频点 (允许小误差)
idx_50hz = np.where((freqs >= 49) & (freqs <= 51))[0]

if len(idx_50hz) == 0:
    print("未检测到 50Hz 信号，请检查信号源连接！")
    sys.exit()

# 提取 50Hz 的残余差分电压
peak_amplitude_uv = np.max(fft_vals[idx_50hz]) 
v_out_pp_uv = peak_amplitude_uv * 2            

# 折算到输入端 (因为系统增益是 6)
v_in_pp_uv = v_out_pp_uv / 6.0

# ================= 计算 CMRR =================
v_cm_pp_uv = INJECTED_VCM_PP_MV * 1000.0
cmrr = 20 * np.log10(v_cm_pp_uv / v_in_pp_uv)

print("-" * 50)
print(f" 注入共模电压: {INJECTED_VCM_PP_MV} mVpp")
print(f" 通道 {TARGET_CHANNEL} 输出残余 50Hz 峰峰值: {v_out_pp_uv:.2f} µV")
print(f" 折算到输入端 50Hz 峰峰值: {v_in_pp_uv:.2f} µV")
print(f" 计算得出 CMRR: {cmrr:.2f} dB")
print("-" * 50)
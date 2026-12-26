import sys
import serial
import numpy as np
from scipy import signal
from queue import Queue, Empty
from PyQt5 import QtWidgets, QtCore
import pyqtgraph as pg
import threading

# ================= 配置区 =================
COM_PORT = 'COM12'      
BAUD_RATE = 500000      
FS = 500                
WINDOW_SEC = 5          
PLOT_POINTS = FS * WINDOW_SEC 
CHANNELS = 8
LEAD_NAMES = ["Lead I", "Lead II", "V1", "V2", "V3", "V4", "V5", "V6"]
# ==========================================

# 初始化滤波器
b_notch, a_notch = signal.iirnotch(50, Q=30, fs=FS)
b_high, a_high = signal.butter(2, 0.5/(FS/2), btype='high')

class SerialWorker(threading.Thread):
    """后台工作线程：负责读串口、解包、滤波"""
    def __init__(self, queue):
        super().__init__()
        self.queue = queue
        self.daemon = True # 主程序退出时自动关闭
        self.running = True
        
        # 滤波器状态
        self.zi_notch = [signal.lfilter_zi(b_notch, a_notch) * 0 for _ in range(CHANNELS)]
        self.zi_high = [signal.lfilter_zi(b_high, a_high) * 0 for _ in range(CHANNELS)]
        
        try:
            self.ser = serial.Serial(COM_PORT, BAUD_RATE, timeout=0.05)
        except Exception as e:
            print(f"串口打开失败: {e}")
            self.running = False

    def run(self):
        rx_buffer = bytearray()
        while self.running:
            try:
                # 1. 读串口
                if self.ser.in_waiting > 0:
                    rx_buffer.extend(self.ser.read(self.ser.in_waiting))
                
                # 2. 解析
                while len(rx_buffer) >= 28:
                    # 状态帧
                    if rx_buffer[0] == 0xAA and rx_buffer[3] == 0x55:
                        # 把报警状态发给 UI
                        self.queue.put(('status', (rx_buffer[1], rx_buffer[2])))
                        rx_buffer = rx_buffer[4:]
                        continue
                    
                    # 数据帧
                    if (rx_buffer[0] & 0xF0) == 0xC0:
                        frame = rx_buffer[:28]
                        if (sum(frame[:27]) & 0xFF) == frame[27]:
                            batch_data = np.zeros((CHANNELS, 1))
                            for i in range(CHANNELS):
                                offset = 3 + i * 3
                                val = (frame[offset] << 16) | (frame[offset+1] << 8) | frame[offset+2]
                                if val & 0x800000: val -= 0x1000000
                                raw_uv = val * 0.04768371582
                                
                                # 单点滤波 (在后台线程跑，不影响 UI)
                                n_val, self.zi_notch[i] = signal.lfilter(b_notch, a_notch, [raw_uv], zi=self.zi_notch[i])
                                f_val, self.zi_high[i] = signal.lfilter(b_high, a_high, n_val, zi=self.zi_high[i])
                                batch_data[i, 0] = f_val[0]
                            
                            # 将滤波后的这 1 帧数据放入队列
                            self.queue.put(('data', batch_data))
                            rx_buffer = rx_buffer[28:]
                        else:
                            rx_buffer = rx_buffer[1:]
                    else:
                        rx_buffer = rx_buffer[1:]
                
                # 稍微休眠，防止死占 CPU
                if self.ser.in_waiting == 0:
                    self.sleep_time = 0.002
                    threading.Event().wait(self.sleep_time)
                    
            except Exception as e:
                print(f"线程异常: {e}")

class ECGMonitor(QtWidgets.QWidget):
    def __init__(self):
        super().__init__()
        self.setWindowTitle("ADS1298 Monitor (Multi-Threading)")
        self.resize(1200, 800)
        
        self.data_matrix = np.zeros((CHANNELS, PLOT_POINTS))
        self.sweep_idx = 0 
        
        # 数据接收队列
        self.queue = Queue()
        
        self.init_ui()
        
        # 启动后台串口线程
        self.worker = SerialWorker(self.queue)
        self.worker.start()
        
        # 主线程刷新定时器 (30ms 刷新一次，即 33fps)
        self.timer = QtCore.QTimer()
        self.timer.timeout.connect(self.update_ui)
        self.timer.start(30)

    def init_ui(self):
        layout = QtWidgets.QVBoxLayout(self)
        
        self.lbl_rld = QtWidgets.QLabel("RLD 状态: 正常")
        self.lbl_rld.setStyleSheet("background-color: #005500; color: white; font-weight: bold; padding: 10px; font-size: 16px;")
        self.lbl_rld.setAlignment(QtCore.Qt.AlignCenter)
        layout.addWidget(self.lbl_rld)

        self.plot_widget = pg.GraphicsLayoutWidget()
        self.curves = []
        self.v_lines = []
        
        for i in range(CHANNELS):
            plot = self.plot_widget.addPlot(row=i, col=0)
            plot.setLabel('left', LEAD_NAMES[i], units='uV')
            plot.showGrid(x=True, y=True, alpha=0.2)
            plot.setYRange(-800, 800)
            plot.getAxis('bottom').setStyle(showValues=False)
            plot.setMouseEnabled(x=False, y=False)
            
            curve = plot.plot(pen=pg.mkPen(color='#00FF00', width=1.5))
            v_line = pg.InfiniteLine(angle=90, pen=pg.mkPen(color='r', width=1, style=QtCore.Qt.DashLine))
            plot.addItem(v_line)
            
            self.curves.append(curve)
            self.v_lines.append(v_line)
            
        layout.addWidget(self.plot_widget)

    def update_ui(self):
        """主线程只负责：拿数据、填数组、画图"""
        batch_collected = 0
        
        # 1. 从队列非阻塞地拿数据（一次性拿完，避免多次刷新）
        while True:
            try:
                msg_type, payload = self.queue.get_nowait()
                
                if msg_type == 'status':
                    self.handle_status(payload[0], payload[1])
                    
                elif msg_type == 'data':
                    # payload 是 (8, 1) 的数组
                    data = payload
                    if batch_collected < PLOT_POINTS:
                        # 写入矩阵
                        self.data_matrix[:, self.sweep_idx] = data[:, 0]
                        self.sweep_idx = (self.sweep_idx + 1) % PLOT_POINTS
                        batch_collected += 1
            except Empty:
                break
                
        # 2. 如果这轮没拿到数据，就不必刷新画面（省 CPU）
        if batch_collected == 0:
            return
            
        # 3. 更新绘图（注意：矩阵已经滚动，这里只需切片）
        for i in range(CHANNELS):
            # 经典扫描拼接：游标后的拼在前面，游标前的拼在后面
            display_data = np.concatenate((self.data_matrix[i, self.sweep_idx:], 
                                           self.data_matrix[i, :self.sweep_idx]))
            self.curves[i].setData(display_data)
            self.v_lines[i].setPos(self.sweep_idx)

    def handle_status(self, f_type, param):
        if f_type == 0x02: 
            if param == 0x10: 
                self.lbl_rld.setText("⚠️ RLD 脱落报警！")
                self.lbl_rld.setStyleSheet("background-color: red; color: white; font-weight: bold; padding: 10px; font-size: 16px;")
                self.blink_rld()
            elif param == 0x11: 
                self.lbl_rld.setText("RLD 状态: 正常")
                self.lbl_rld.setStyleSheet("background-color: #005500; color: white; font-weight: bold; padding: 10px; font-size: 16px;")

    def blink_rld(self):
        self.blink_timer = QtCore.QTimer(self)
        self.blink_count = 0
        def toggle():
            if self.blink_count >= 6 or "正常" in self.lbl_rld.text():
                self.blink_timer.stop()
                return
            if self.blink_count % 2 == 0:
                self.lbl_rld.setStyleSheet("background-color: #550000; color: red; font-weight: bold; padding: 10px; font-size: 16px;")
            else:
                self.lbl_rld.setStyleSheet("background-color: red; color: white; font-weight: bold; padding: 10px; font-size: 16px;")
            self.blink_count += 1
        self.blink_timer.timeout.connect(toggle)
        self.blink_timer.start(250)
        
    def closeEvent(self, event):
        self.worker.running = False
        event.accept()

if __name__ == '__main__':
    app = QtWidgets.QApplication(sys.argv)
    pg.setConfigOption('background', 'k')
    pg.setConfigOption('foreground', 'w')
    monitor = ECGMonitor()
    monitor.show()
    sys.exit(app.exec_())
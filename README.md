# ECG-Device-Lite

## 项目简介
1. 十二导联高精度实时心电采集
2. MCU算力有限，仅作数据搬运，滤波/显示由上位机执行
3. - AFE：ADS1298（最高24位ADC，250~32kSPS，1~12可编程增益）
   - MCU：STM32F103C8T6（性能有限，不建议本地进行数字信号处理）
4. PCB设计
  - 4层（signal-GND-signnal-GND）
  - GND策略：统一地平面，不区分DGND/VGND
  - 混合信号隔离：分区布局+地过孔栅栏
  - ESD：USB type-C（VBUS、CC、D+/D-）、DB15（心电信号）均设置ESD防护器件
5. 电气性能
  - 底噪 < 1.5μV
  - CMRR > 100dB

## 仓库目录
```
ECG-Device-Lite
|__README.md
|__Firmware
   |__FW_V1.0
   |__FW_V1.1
   |__Version.md
|__Hardware
   |__Schematic.pdf
   |__PCB.jpg
   |__PCB_2D.png
|__Software
   |__ecg_plot_1.0.py
   |__ecg_plot_1.1.py
   |__Readme.md
|__Tests
   |__background_noise
   |__CMRR
```

## 系统架构

人体 ->(导联线)-> DB15 -> AFE <->(SPI)<-> MCU <->(UART)<-> CH340 <->(USB2.0)<-> USB type-C <->上位机

## 演进方向
后续项目ECG-Device-Pro，计划实现17导联心电+呼吸阻抗测量，集成电源/存储系统，便携式形态
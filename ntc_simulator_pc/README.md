# NTC 模拟器上位机软件

## 项目概述
该项目是一个基于 Electron 的 NTC 模拟器控制软件，用于实时控制和监控 NTC 模拟器设备。系统提供了直观的数据可视化界面，并支持参数配置和数据导出功能。

## 主要功能

### 1. 设备通信
- 支持串口通信，可自动检测和连接 NTC 模拟器设备
- 波特率可配置（默认 115200）
- 实现了设备状态监控和错误处理

### 2. 参数设置
- 支持 8 个通道的温度设置（CH0-CH7）
- 支持 8 个通道的电阻设置（CH0-CH7）
- 支持 8 个通道的参考电压设置（CH0-CH7）
- 支持 NTC 表索引设置
- 支持背光和系统参考电压设置

### 3. DAC 控制
- 支持直接设置 DAC 原始电压值
- 实时显示 DAC 输出状态

### 4. 文件传输
- 支持 NTC 表文件传输
- 支持固件升级

### 5. 数据显示
- 实时显示各通道参数
- 数据可视化图表
- 设备状态监控

### 6. 数据存储
- CSV 格式数据导出
- 记录时间戳和通道参数

## 通信协议

### 协议格式
```
[帧头(2字节)] [命令(1字节)] [数据长度(1字节)] [数据(0-255字节)] [校验和(1字节)]
```

- 帧头：0xAA 0x55
- 命令：请求命令 (0x01-0x06) 或响应命令 (0x81-0x86)
- 数据长度：0-255
- 数据：命令相关的数据
- 校验和：所有字节累加和（模 256）

### 命令列表

#### 请求命令
- `0x01`: SET_PARAM - 设置参数
- `0x02`: GET_PARAM - 获取参数
- `0x03`: FILE_START - 文件传输开始
- `0x04`: FILE_DATA - 文件数据
- `0x05`: FILE_END - 文件传输结束
- `0x06`: SET_DAC_RAW_VOLTAGE - 设置 DAC 原始电压

#### 响应命令
- `0x81`: RESP_SET_PARAM
- `0x82`: RESP_GET_PARAM
- `0x83`: RESP_FILE_START
- `0x84`: RESP_FILE_DATA
- `0x85`: RESP_FILE_END
- `0x86`: RESP_SET_DAC_RAW_VOLTAGE

### 参数类型

#### 温度参数 (0x00-0x07)
- `0x00`: CH0_TEMP
- `0x01`: CH1_TEMP
- ...
- `0x07`: CH7_TEMP

#### 电阻参数 (0x08-0x0F)
- `0x08`: CH0_RES
- `0x09`: CH1_RES
- ...
- `0x0F`: CH7_RES

#### 参考电压参数 (0x10-0x17)
- `0x10`: CH0_REF_VOLT
- `0x11`: CH1_REF_VOLT
- ...
- `0x17`: CH7_REF_VOLT

#### 其他参数
- `0x18`: BACKLIGHT - 背光
- `0x19`: SYS_REF_VOLT - 系统参考电压
- `0x1A-0x21`: NTC 表索引 (CH0-CH7)

## 开发环境
- 操作系统：Windows / macOS / Linux
- 开发框架：Electron
- 主要语言：JavaScript/Node.js
- UI 框架：Bootstrap 5
- 图表库：Chart.js

## 安装与运行

### 安装依赖
```bash
npm install
```

### 运行应用
```bash
npm start
```

## 项目结构
```
ntc_simulator_pc/
├── main.js              # Electron 主进程
├── index.html           # 主界面 HTML
├── renderer.js          # 渲染进程脚本
├── protocol.js          # 协议处理模块
├── package.json         # 项目配置
├── README.md            # 项目说明
└── data/                # 数据存储目录
```

## 注意事项
1. 串口连接时需要正确选择端口和波特率
2. 数据包校验必须通过才会进行解析
3. 确保数据缓冲区足够大以处理连续数据
4. 注意处理数据包分片和重组


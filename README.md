# NTC Simulator / z_ntc_simulator

## 项目简介
- 本项目为 NTC（负温度系数热敏电阻）模拟器，包括在嵌入式设备上的固件代码和一个用于在 PC 上运行的模拟/调试前端（基于 Node/Vite）。
- 主要用途：开发与调试 NTC 相关固件、快速验证热敏电阻仿真数据与协议交互。



## 主要特性
- 嵌入式固件（Zephyr/CMake 构建系统兼容）
- PC 端模拟与可视化前端（位于 `ntc_simulator_pc/`）
- 支持将 CSV 数据转换为固件可用的 BIN 格式（见 `doc/`）

## 仓库结构（摘要）
- `src/`：嵌入式固件源代码（主入口 `main.c` 等）
- `boards/`：板级覆盖配置与自定义 overlay
- `component/`：可复用组件（示例：MultiButton）
- `doc/`：项目文档与说明（CSV 转 BIN 规则、存储布局等）
- `ntc_simulator_pc/`：PC 端模拟器与前端工程（基于 Node + Vite）
- `build/`：构建产物（由 CMake/Ninja 或 Zephyr 构建系统生成）

## 依赖与环境
- Zephyr 开发环境（工具链、SDK、`west`/CMake）：用于编译固件。请参考 Zephyr 官方安装指南以配置开发环境。
- Node.js（用于 PC 端前端）：建议 Node 16+ 或相近 LTS 版本。

## 快速开始

1) 编译固件（通用示例）

```bash
# 使用 west（若使用 west 管理）
# west build -b <board> -s .

# 或使用 CMake + Ninja（在项目根目录）
mkdir -p build
cd build
cmake -S .. -B . -GNinja -DBOARD=<your-board>  # 根据具体板子替换 <your-board>
ninja
```

注意：具体板名与构建选项请参考本项目的 `boards/` 与 Zephyr 文档。

2) 运行 PC 端模拟器（开发模式）

```bash
cd ntc_simulator_pc
npm install
npm run dev
```

常用脚本（根据 `package.json`）
- `npm run build`：构建生产包
- `npm run dev`：本地调试（热重载）

3) CSV 转 BIN（工具说明）
- 项目中包含 `doc/CSV转BIN文件规则.md`，请参阅该文档了解如何将 `ntc_data_*.csv` 转换为固件可用的二进制表格。

## 开发指南
- 代码入口：`src/main.c`，硬件抽象与驱动在 `src/` 目录下按模块组织。
- 如果要添加新的 NTC 表或测试数据，请将 CSV 文件放入 `ntc_simulator_pc/data/` 或根目录并按照 `doc/` 中规则转换。
- 对于 PC 前端，遵循前端目录 `ntc_simulator_pc/src/` 的组件结构进行开发。

## 测试与调试
- 使用你的调试器或 OpenOCD（项目根有 `openocd.cfg`）将固件烧录到目标设备并进行串口或调试输出监测。
- PC 端前端可通过 WebSocket/串口与固件交互（具体协议见 `protocol.js`）。

## 贡献
- 欢迎提交 issue 与 PR。请在 PR 中包含变更说明与复现步骤。

## 许可证
- 请在合并前确认本仓库的许可证声明（若未包含，请与项目负责人确认）。

## 联系
- 如需帮助，请在仓库 issue 中描述环境、复现步骤与期望行为。

## 示例截图
下面是项目界面或示意流程截图（位于 `doc/` 目录）：

![示意图](doc/Snipaste_2026-02-04_20-12-46.png)

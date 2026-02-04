# 前端框架迁移指南：Bootstrap + 原生 JS → Vue 3 + Tailwind CSS

## 迁移概述

本次迁移将把 NTC 模拟器控制软件从 Bootstrap + 原生 JavaScript 迁移到 Vue 3 + Tailwind CSS。

## 已完成的配置

### 1. 依赖更新
- ✅ Vue 3.3.4
- ✅ Tailwind CSS 3.4.0
- ✅ Vite 5.0.0
- ✅ PostCSS 和 Autoprefixer

### 2. 配置文件
- ✅ `vite.config.js` - Vite 构建配置
- ✅ `tailwind.config.js` - Tailwind CSS 配置
- ✅ `postcss.config.js` - PostCSS 配置
- ✅ `src/style.css` - 全局样式和 Tailwind 指令

### 3. 目录结构
- ✅ `src/components/` - Vue 组件
- ✅ `src/composables/` - Vue 组合式函数
- ✅ `src/stores/` - 状态管理（可选）

## 下一步工作

### 1. 安装依赖
```bash
npm install
```

### 2. 创建 Vue 应用入口文件
- `src/main.js` - Vue 应用入口
- `src/App.vue` - 根组件

### 3. 迁移组件（按优先级）

#### 高优先级
1. **设备连接组件** (`DeviceConnection.vue`)
   - 串口选择
   - 波特率设置
   - 连接/断开按钮
   - 状态显示

2. **调试输出组件** (`DebugOutput.vue`)
   - 日志显示
   - 自动滚动
   - 清除日志

3. **通道表格组件** (`ChannelTable.vue`)
   - 8 通道数据显示
   - 自动刷新
   - 手动刷新

#### 中优先级
4. **参数设置组件** (`ParameterSettings.vue`)
   - 通道参数卡片
   - 配置选择下拉菜单
   - 系统参数设置
   - DAC 控制

5. **文件传输组件** (`FileTransfer.vue`)
   - 文件选择
   - 传输进度
   - 传输状态

6. **数据导出组件** (`DataExport.vue`)
   - CSV 导出
   - 参数导出

### 4. 创建组合式函数 (Composables)

- `useSerialPort.js` - 串口通信逻辑
- `useProtocol.js` - 协议处理逻辑
- `useChannelData.js` - 通道数据管理

### 5. 状态管理

考虑使用 Pinia 或 Vue 3 的响应式 API 来管理全局状态。

## 注意事项

1. **Electron 集成**
   - 保持 `main.js` 中的 IPC 通信不变
   - 在 Vue 组件中使用 `window.electronAPI` 或 `ipcRenderer`

2. **协议模块**
   - `protocol.js` 可以继续使用
   - 将其封装为 ES6 模块或 Vue composable

3. **样式迁移**
   - 将 Bootstrap 类替换为 Tailwind CSS 类
   - 保持现有的视觉效果

4. **逐步迁移**
   - 可以保持原有代码运行，逐步迁移组件
   - 使用条件渲染在旧代码和新组件之间切换

## 迁移检查清单

- [ ] 安装所有依赖
- [ ] 创建 Vue 应用入口
- [ ] 迁移设备连接组件
- [ ] 迁移调试输出组件
- [ ] 迁移通道表格组件
- [ ] 迁移参数设置组件
- [ ] 迁移文件传输组件
- [ ] 迁移数据导出组件
- [ ] 测试所有功能
- [ ] 移除 Bootstrap 依赖
- [ ] 清理旧代码

## 参考资源

- [Vue 3 文档](https://vuejs.org/)
- [Tailwind CSS 文档](https://tailwindcss.com/)
- [Vite 文档](https://vitejs.dev/)
- [Electron + Vue 集成指南](https://www.electronjs.org/docs/latest/tutorial/tutorial-prerequisites)







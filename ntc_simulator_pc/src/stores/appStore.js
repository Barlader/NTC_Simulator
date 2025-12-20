// 全局状态管理
import { reactive, provide, inject } from 'vue';

const state = reactive({
  isConnected: false,
  currentPort: null,
  currentBaudRate: 115200,
  channelData: {},
  autoRefreshEnabled: false,
  autoRefreshInterval: null,
  autoRefreshDelay: 5000,
  // 存储共享的协议和electron实例（单例模式）
  protocolInstance: null,
  electronInstance: null,
  // DEBUG信息显示控制
  showDebug: false,
});

// 初始化通道数据
for (let ch = 0; ch < 8; ch++) {
  state.channelData[ch] = {
    temp: null,
    res: null,
    refVolt: null,
    ntcIdx: null
  };
}

// 启动自动刷新
export function startAutoRefresh(protocol, electron, onLog) {
  if (state.autoRefreshInterval) {
    return; // 已经在运行
  }
  
  state.autoRefreshEnabled = true;
  
  const refresh = async () => {
    if (!state.isConnected || !protocol || !protocol.isAvailable) {
      stopAutoRefresh();
      return;
    }
    
    try {
      await protocol.refreshAllParams(electron, onLog);
    } catch (error) {
      if (onLog) {
        onLog(`自动刷新失败: ${error.message}`, 'error');
      }
    }
  };
  
  // 立即刷新一次
  refresh();
  
  // 设置定时器
  state.autoRefreshInterval = setInterval(refresh, state.autoRefreshDelay);
}

// 停止自动刷新
export function stopAutoRefresh() {
  if (state.autoRefreshInterval) {
    clearInterval(state.autoRefreshInterval);
    state.autoRefreshInterval = null;
  }
  state.autoRefreshEnabled = false;
}

export function useAppStore() {
  return state;
}

export function provideAppStore() {
  provide('appStore', state);
}

export function injectAppStore() {
  return inject('appStore', state);
}


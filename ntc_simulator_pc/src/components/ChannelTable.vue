<template>
  <div class="h-full flex flex-col p-5">
    <div class="flex justify-between items-center mb-5">
      <h4 class="text-lg font-semibold">通道表格</h4>
      <div class="flex gap-2">
        <button @click="refreshAll" class="btn btn-primary btn-sm">
          手动刷新
        </button>
        <button 
          @click="toggleAutoRefresh"
          :class="['btn btn-sm', autoRefresh ? 'btn-success' : 'btn-secondary']"
        >
          {{ autoRefresh ? '关闭自动刷新' : '开启自动刷新' }}
        </button>
      </div>
    </div>
    <div class="flex-1 overflow-auto">
      <table class="w-full border-collapse">
        <thead class="bg-blue-600 text-white">
          <tr>
            <th class="px-4 py-3 text-left font-semibold">通道</th>
            <th class="px-4 py-3 text-left font-semibold">温度 (°C)</th>
            <th class="px-4 py-3 text-left font-semibold">电阻 (Ω)</th>
            <th class="px-4 py-3 text-left font-semibold">参考电压 (mV)</th>
            <th class="px-4 py-3 text-left font-semibold">NTC 表索引</th>
          </tr>
        </thead>
        <tbody>
          <tr 
            v-for="ch in 8" 
            :key="ch"
            class="border-b border-gray-200 hover:bg-blue-50"
          >
            <td class="px-4 py-3">{{ ch }}</td>
            <td class="px-4 py-3">{{ channelData[ch - 1]?.temp ?? '-' }}</td>
            <td class="px-4 py-3">{{ channelData[ch - 1]?.res ?? '-' }}</td>
            <td class="px-4 py-3">{{ channelData[ch - 1]?.refVolt ?? '-' }}</td>
            <td class="px-4 py-3">{{ channelData[ch - 1]?.ntcIdx ?? '-' }}</td>
          </tr>
        </tbody>
      </table>
    </div>
  </div>
</template>

<script setup>
import { computed, onUnmounted } from 'vue';
import { useAppStore, startAutoRefresh, stopAutoRefresh } from '../stores/appStore';
import { useProtocol } from '../composables/useProtocol';
import { useElectron } from '../composables/useElectron';

const store = useAppStore();
const electron = useElectron();

// 使用单例模式：复用store中的protocol实例
// 如果store中已有实例，则复用；否则创建新实例（通常由DeviceConnection创建）
if (!store.protocolInstance) {
  store.protocolInstance = useProtocol(store, null);
}
const protocol = store.protocolInstance;

const channelData = computed(() => store.channelData);
const autoRefresh = computed(() => store.autoRefreshEnabled);

// 日志函数
const onLog = (message, type = 'info') => {
  if (type === 'error') {
    console.error(message);
  } else {
    console.log(message);
  }
};

const refreshAll = async () => {
  if (!store.isConnected || !protocol.isAvailable || !electron.isElectron) {
    console.warn('设备未连接或协议不可用');
    return;
  }
  
  try {
    await protocol.refreshAllParams(electron, onLog);
  } catch (error) {
    console.error('刷新所有参数失败:', error);
  }
};

const toggleAutoRefresh = () => {
  if (store.autoRefreshEnabled) {
    stopAutoRefresh();
  } else {
    if (!store.isConnected || !protocol.isAvailable || !electron.isElectron) {
      console.warn('设备未连接或协议不可用');
      return;
    }
    startAutoRefresh(protocol, electron, onLog);
  }
};

// 组件卸载时停止自动刷新
onUnmounted(() => {
  if (store.autoRefreshEnabled) {
    stopAutoRefresh();
  }
});
</script>


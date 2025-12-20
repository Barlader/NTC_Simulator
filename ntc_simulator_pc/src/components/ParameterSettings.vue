<template>
  <div class="h-full overflow-auto p-5">
    <div v-if="!isConnected" class="flex items-center justify-center h-full text-gray-500">
      <p>请先连接设备以显示参数设置</p>
    </div>
    <div v-else>
      <div class="text-right mb-3">
        <button @click="saveParams" class="btn btn-danger btn-sm mr-2">
          保存参数
        </button>
        <button @click="refreshAll" class="btn btn-primary btn-sm mr-2">
          手动刷新所有参数
        </button>
        <button 
          @click="toggleAutoRefresh"
          :class="['btn btn-sm', autoRefresh ? 'btn-success' : 'btn-secondary']"
        >
          {{ autoRefresh ? '关闭自动刷新' : '开启自动刷新' }}
        </button>
      </div>
      
      <!-- 通道参数卡片 -->
      <div class="grid grid-cols-1 md:grid-cols-2 gap-4 mb-5">
        <ChannelCard 
          v-for="ch in 8" 
          :key="ch"
          :channel="ch - 1"
        />
      </div>

      <!-- 系统参数 -->
      <div class="bg-gray-50 rounded-lg p-5 mb-5">
        <h5 class="text-lg font-semibold mb-4">系统参数</h5>
        <div class="grid grid-cols-1 md:grid-cols-2 gap-4">
          <div>
            <label class="form-label">背光</label>
            <div class="flex gap-2">
              <input 
                type="number" 
                v-model="backlight"
                min="0" 
                max="100" 
                class="form-control"
              >
              <button @click="setBacklight" class="btn btn-primary btn-sm">
                设置
              </button>
            </div>
          </div>
          <div>
            <label class="form-label">系统参考电压 (mV)</label>
            <div class="flex gap-2">
              <input 
                type="number" 
                v-model="sysRefVolt"
                min="0" 
                max="5000" 
                class="form-control"
              >
              <button @click="setSysRefVolt" class="btn btn-primary btn-sm">
                设置
              </button>
            </div>
          </div>
        </div>
      </div>

      <!-- DAC 控制 -->
      <div class="bg-gray-50 rounded-lg p-5">
        <h5 class="text-lg font-semibold mb-4">DAC 原始电压控制</h5>
        <div class="grid grid-cols-1 md:grid-cols-2 gap-4 mb-4">
          <div>
            <label class="form-label">通道 A (0-65535)</label>
            <input type="number" v-model="dacValues.a" min="0" max="65535" class="form-control">
          </div>
          <div>
            <label class="form-label">通道 B (0-65535)</label>
            <input type="number" v-model="dacValues.b" min="0" max="65535" class="form-control">
          </div>
          <div>
            <label class="form-label">通道 C (0-65535)</label>
            <input type="number" v-model="dacValues.c" min="0" max="65535" class="form-control">
          </div>
          <div>
            <label class="form-label">通道 D (0-65535)</label>
            <input type="number" v-model="dacValues.d" min="0" max="65535" class="form-control">
          </div>
        </div>
        <div class="flex gap-2">
          <button @click="setDacRawVoltage" class="btn btn-primary">
            设置所有 DAC 通道
          </button>
          <button @click="clearAllDac" class="btn btn-secondary">
            清零所有通道
          </button>
        </div>
      </div>
    </div>
  </div>
</template>

<script setup>
import { ref, computed, onUnmounted } from 'vue';
import { useAppStore, startAutoRefresh, stopAutoRefresh } from '../stores/appStore';
import { useProtocol } from '../composables/useProtocol';
import { useElectron } from '../composables/useElectron';
import ChannelCard from './ChannelCard.vue';

const store = useAppStore();
const electron = useElectron();

// 使用单例模式：复用store中的protocol实例
// 如果store中已有实例，则复用；否则创建新实例（通常由DeviceConnection创建）
if (!store.protocolInstance) {
  store.protocolInstance = useProtocol(store, null);
}
const protocol = store.protocolInstance;

const isConnected = computed(() => store.isConnected);
const autoRefresh = computed(() => store.autoRefreshEnabled);
const backlight = ref(50);
const sysRefVolt = ref(3300);
const dacValues = ref({ a: 0, b: 0, c: 0, d: 0 });

// 日志函数
const onLog = (message, type = 'info') => {
  if (type === 'error') {
    console.error(message);
  } else {
    console.log(message);
  }
};

const refreshAll = async () => {
  if (!isConnected.value || !protocol.isAvailable || !electron.isElectron) {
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
    if (!isConnected.value || !protocol.isAvailable || !electron.isElectron) {
      console.warn('设备未连接或协议不可用');
      return;
    }
    startAutoRefresh(protocol, electron, onLog);
  }
};

const setBacklight = async () => {
  if (!isConnected.value || !protocol.isAvailable || !electron.isElectron) {
    console.warn('设备未连接或协议不可用');
    return;
  }
  
  const value = parseInt(backlight.value);
  if (isNaN(value) || value < 0 || value > 100) {
    console.error('背光值必须在 0-100 之间');
    return;
  }
  
  try {
    // 获取PROTOCOL常量
    const PROTOCOL = protocol.PROTOCOL;
    if (!PROTOCOL) {
      console.error('无法获取协议常量');
      return;
    }
    
    if (protocol.setSystemParam) {
      await protocol.setSystemParam(PROTOCOL.PARAM_TYPE_BACKLIGHT, value, electron);
      console.log(`背光设置成功: ${value}`);
    } else {
      console.error('setSystemParam方法不可用');
    }
  } catch (error) {
    console.error(`设置背光失败: ${error.message}`);
  }
};

const setSysRefVolt = async () => {
  if (!isConnected.value || !protocol.isAvailable || !electron.isElectron) {
    console.warn('设备未连接或协议不可用');
    return;
  }
  
  const value = parseFloat(sysRefVolt.value);
  if (isNaN(value) || value < 0 || value > 5000) {
    console.error('系统参考电压值必须在 0-5000 mV 之间');
    return;
  }
  
  try {
    // 获取PROTOCOL常量
    const PROTOCOL = protocol.PROTOCOL;
    if (!PROTOCOL) {
      console.error('无法获取协议常量');
      return;
    }
    
    if (protocol.setSystemParam) {
      await protocol.setSystemParam(PROTOCOL.PARAM_TYPE_SYS_REF_VOLT, Math.round(value), electron);
      console.log(`系统参考电压设置成功: ${value} mV`);
    } else {
      console.error('setSystemParam方法不可用');
    }
  } catch (error) {
    console.error(`设置系统参考电压失败: ${error.message}`);
  }
};

const setDacRawVoltage = async () => {
  if (!isConnected.value || !protocol.isAvailable || !electron.isElectron) {
    console.warn('设备未连接或协议不可用');
    return;
  }
  
  const va = parseInt(dacValues.value.a) || 0;
  const vb = parseInt(dacValues.value.b) || 0;
  const vc = parseInt(dacValues.value.c) || 0;
  const vd = parseInt(dacValues.value.d) || 0;
  
  // 验证值
  if (isNaN(va) || va < 0 || va > 65535 ||
      isNaN(vb) || vb < 0 || vb > 65535 ||
      isNaN(vc) || vc < 0 || vc > 65535 ||
      isNaN(vd) || vd < 0 || vd > 65535) {
    console.error('电压值必须在 0-65535 之间');
    return;
  }
  
  try {
    if (protocol.setDacRawVoltage) {
      await protocol.setDacRawVoltage(va, vb, vc, vd, electron);
      console.log(`DAC 设置成功: A=${va}, B=${vb}, C=${vc}, D=${vd}`);
    } else {
      console.error('DAC设置方法不可用');
    }
  } catch (error) {
    console.error(`设置 DAC 失败: ${error.message}`);
  }
};

const clearAllDac = () => {
  dacValues.value = { a: 0, b: 0, c: 0, d: 0 };
};

const saveParams = async () => {
  if (!isConnected.value) {
    alert('请先连接设备');
    return;
  }
  
  if (!protocol.isAvailable) {
    alert('协议模块未加载，请检查应用配置');
    console.error('协议模块不可用');
    return;
  }
  
  if (!electron.isElectron) {
    alert('当前环境不支持串口通信');
    return;
  }
  
  if (!protocol.saveParams) {
    alert('保存参数功能不可用，请检查协议版本');
    console.error('saveParams方法不存在');
    return;
  }
  
  try {
    await protocol.saveParams(electron);
    console.log('参数保存成功');
    alert('参数已成功保存到Flash存储');
  } catch (error) {
    console.error(`保存参数失败: ${error.message}`);
    alert(`保存参数失败: ${error.message}`);
  }
};

// 组件卸载时停止自动刷新
onUnmounted(() => {
  if (store.autoRefreshEnabled) {
    stopAutoRefresh();
  }
});
</script>


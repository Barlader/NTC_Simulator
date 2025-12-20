<template>
  <div class="card hover:shadow-xl transition-all">
    <div class="gradient-header text-white px-4 py-3 flex justify-between items-center">
      <span class="font-semibold">通道 {{ channel + 1 }}</span>
      <select 
        v-model="selectedConfig"
        @change="applyConfig"
        class="bg-white/20 border border-white/30 text-white px-3 py-1 rounded text-sm"
      >
        <option value="">自定义配置</option>
        <option value="temp-25">25°C 标准温度</option>
        <option value="temp-0">0°C 低温</option>
        <option value="temp-50">50°C 中温</option>
        <option value="temp-100">100°C 高温</option>
        <option value="res-10k">10kΩ 标准电阻</option>
        <option value="res-100k">100kΩ 高阻值</option>
        <option value="ntc-table0">NTC 表 0</option>
        <option value="ntc-table1">NTC 表 1</option>
        <option value="ntc-table2">NTC 表 2</option>
      </select>
    </div>
    <div class="card-body p-4">
      <div class="grid grid-cols-1 md:grid-cols-3 gap-4 mb-4">
        <div>
          <label class="form-label">温度 (°C)</label>
          <div class="flex gap-2">
            <input 
              type="number" 
              v-model.number="params.temp"
              step="0.1"
              class="form-control"
            >
            <button @click="setParam('temp')" class="btn btn-primary btn-sm">
              设置
            </button>
          </div>
        </div>
        <div>
          <label class="form-label">电阻 (Ω)</label>
          <div class="flex gap-2">
            <input 
              type="number" 
              v-model.number="params.res"
              step="0.1"
              class="form-control"
            >
            <button @click="setParam('res')" class="btn btn-primary btn-sm">
              设置
            </button>
          </div>
        </div>
        <div>
          <label class="form-label">参考电压 (mV)</label>
          <div class="flex gap-2">
            <input 
              type="number" 
              v-model.number="params.refVolt"
              step="0.1"
              class="form-control"
            >
            <button @click="setParam('ref_volt')" class="btn btn-primary btn-sm">
              设置
            </button>
          </div>
        </div>
      </div>
      <div class="grid grid-cols-1 md:grid-cols-2 gap-4">
        <div>
          <label class="form-label">NTC 表索引</label>
          <div class="flex gap-2">
            <input 
              type="number" 
              v-model.number="params.ntcIdx"
              min="0" 
              max="9"
              class="form-control"
            >
            <button @click="setParam('ntc_idx')" class="btn btn-primary btn-sm">
              设置
            </button>
          </div>
        </div>
        <div class="flex gap-2 items-end">
          <button @click="getParam('temp')" class="btn btn-info btn-sm">
            获取温度
          </button>
          <button @click="getParam('res')" class="btn btn-info btn-sm">
            获取电阻
          </button>
        </div>
      </div>
    </div>
  </div>
</template>

<script setup>
import { ref, computed, watch } from 'vue';
import { useAppStore } from '../stores/appStore';
import { useProtocol } from '../composables/useProtocol';
import { useElectron } from '../composables/useElectron';

const props = defineProps({
  channel: {
    type: Number,
    required: true
  }
});

const store = useAppStore();
const electron = useElectron();

// 使用单例模式：复用store中的protocol实例
// 如果store中已有实例，则复用；否则创建新实例（通常由DeviceConnection创建）
if (!store.protocolInstance) {
  store.protocolInstance = useProtocol(store, null);
}
const protocol = store.protocolInstance;

const selectedConfig = ref('');

// 从 store 获取通道数据，如果没有则使用默认值
const channelData = computed(() => store.channelData[props.channel] || {
  temp: null,
  res: null,
  refVolt: null,
  ntcIdx: null
});

// 参数输入值
const params = ref({
  temp: null,
  res: null,
  refVolt: null,
  ntcIdx: null
});

// 当 store 中的数据更新时，同步到输入框
watch(() => store.channelData[props.channel], (newData) => {
  if (newData) {
    if (newData.temp !== null && newData.temp !== undefined) {
      params.value.temp = newData.temp;
    }
    if (newData.res !== null && newData.res !== undefined) {
      params.value.res = newData.res;
    }
    if (newData.refVolt !== null && newData.refVolt !== undefined) {
      params.value.refVolt = newData.refVolt;
    }
    if (newData.ntcIdx !== null && newData.ntcIdx !== undefined) {
      params.value.ntcIdx = newData.ntcIdx;
    }
  }
}, { deep: true, immediate: true });

const configs = {
  'temp-25': { temp: 25, refVolt: 3300 },
  'temp-0': { temp: 0, refVolt: 3300 },
  'temp-50': { temp: 50, refVolt: 3300 },
  'temp-100': { temp: 100, refVolt: 3300 },
  'res-10k': { res: 10000, refVolt: 3300 },
  'res-100k': { res: 100000, refVolt: 3300 },
  'ntc-table0': { ntcIdx: 0 },
  'ntc-table1': { ntcIdx: 1 },
  'ntc-table2': { ntcIdx: 2 }
};

const applyConfig = () => {
  if (!selectedConfig.value) return;
  const config = configs[selectedConfig.value];
  if (config) {
    Object.assign(params.value, config);
    // TODO: 自动设置参数
  }
};

const setParam = async (type) => {
  if (!protocol.isAvailable || !electron.isElectron) return;
  
  let value;
  switch (type) {
    case 'temp':
      value = params.value.temp;
      break;
    case 'res':
      value = params.value.res;
      break;
    case 'ref_volt':
      value = params.value.refVolt;
      break;
    case 'ntc_idx':
      value = params.value.ntcIdx;
      break;
    default:
      return;
  }
  
  if (value === null || value === undefined) {
    console.warn(`通道 ${props.channel} 参数 ${type} 值为空`);
    return;
  }
  
  try {
    await protocol.setParam(props.channel, type, value, electron);
  } catch (error) {
    console.error(`设置通道 ${props.channel} 参数 ${type} 失败:`, error);
  }
};

const getParam = async (type) => {
  if (!protocol.isAvailable || !electron.isElectron) return;
  
  try {
    await protocol.getParam(props.channel, type, electron);
  } catch (error) {
    console.error(`获取通道 ${props.channel} 参数 ${type} 失败:`, error);
  }
};
</script>

<style scoped>
.gradient-header {
  background: linear-gradient(135deg, #0d6efd, #764ba2);
}
</style>


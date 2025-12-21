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
      <div class="mb-4">
        <button 
          @click="setAllParams" 
          class="btn btn-success btn-sm w-full"
          :disabled="!isConnected || isSetting"
        >
          {{ isSetting ? '设置中...' : '一键设置通道' }}
        </button>
      </div>
      <div class="space-y-4">
        <div>
          <label class="form-label">温度 (°C)</label>
          <input 
            type="number" 
            v-model.number="params.temp"
            step="0.1"
            class="form-control"
          >
        </div>
        <div>
          <label class="form-label">上拉电阻 (Ω)</label>
          <input 
            type="number" 
            v-model.number="params.res"
            step="0.1"
            class="form-control"
          >
        </div>
        <div>
          <label class="form-label">NTC 电阻 (Ω) <span class="text-xs text-gray-500">(自动从NTC表获取，不可修改)</span></label>
          <div class="flex gap-2">
            <input 
              type="number" 
              v-model.number="ntcResistance"
              step="0.1"
              class="form-control"
              placeholder="从NTC表自动获取"
              readonly
              disabled
            >
            <button 
              v-if="autoNtcResistance === null" 
              @click="loadNtcTable" 
              class="btn btn-secondary btn-sm"
              title="从设备加载NTC表"
            >
              加载表
            </button>
          </div>
          <div v-if="autoNtcResistance !== null" class="text-xs text-gray-500 mt-1">
            已从NTC表自动获取: {{ autoNtcResistance.toLocaleString() }} Ω
          </div>
          <div v-else class="text-xs text-gray-400 mt-1">
            请设置温度和NTC表索引后自动获取
          </div>
        </div>
        <div>
          <label class="form-label">参考电压 (mV)</label>
          <input 
            type="number" 
            v-model.number="params.refVolt"
            step="0.1"
            class="form-control"
          >
        </div>
        <div>
          <label class="form-label">NTC 表索引</label>
          <input 
            type="number" 
            v-model.number="params.ntcIdx"
            min="0" 
            max="9"
            class="form-control"
          >
        </div>
        <div class="pt-2 border-t border-gray-200">
          <label class="form-label text-gray-600">计算电压</label>
          <div class="bg-gray-50 rounded px-3 py-2">
            <div class="text-lg font-semibold text-blue-600">
              {{ calculatedVoltage !== null ? calculatedVoltage.toFixed(2) + ' mV' : '--' }}
            </div>
            <div class="text-xs text-gray-500 mt-1">
              公式: Vout = Vref × R_ntc / (R_up + R_ntc)
            </div>
          </div>
        </div>
      </div>
    </div>
  </div>
</template>

<script setup>
import { ref, computed, watch, onMounted, nextTick } from 'vue';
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

// NTC电阻值（只能从NTC表自动获取，不允许手动修改）
const ntcResistance = ref(null);
// 自动从NTC表获取的电阻值（用于显示提示信息）
const autoNtcResistance = ref(null);
const isSetting = ref(false);
const isConnected = computed(() => store.isConnected);
// 标记是否已经从 store 初始化过（防止重复初始化覆盖用户输入）
const isInitialized = ref(false);

/**
 * 从NTC表中根据温度查找电阻值
 * @param {Buffer} ntcTableData - NTC表数据
 * @param {number} temperature - 温度值（0.1°C单位，例如250表示25.0°C）
 * @returns {number|null} 电阻值（Ω），如果查找失败返回null
 */
const getResistanceFromNtcTable = (ntcTableData, temperature) => {
  if (!ntcTableData || ntcTableData.length < 18) {
    return null;
  }
  
  try {
    // 检查magic code (0xAA55)
    const magic = ntcTableData.readUInt16LE(0);
    if (magic !== 0xAA55) {
      console.warn('NTC表magic code无效:', magic.toString(16));
      return null;
    }
    
    // 读取start_temp和step_sum (little endian, int16_t)
    const startTemp = ntcTableData.readInt16LE(14);
    const stepSum = ntcTableData.readInt16LE(16);
    
    // 转换温度从0.1°C到°C
    const tempC = Math.round(temperature / 10);
    
    // 计算索引
    const index = tempC - startTemp;
    
    if (index < 0 || index >= stepSum) {
      console.warn(`温度 ${tempC}°C 超出NTC表范围 [${startTemp}°C, ${startTemp + stepSum - 1}°C]`);
      return null;
    }
    
    // 读取电阻值 (offset: 18 + index * 4, uint32_t, little endian)
    const resistanceOffset = 18 + (index * 4);
    if (resistanceOffset + 4 > ntcTableData.length) {
      console.warn('NTC表数据长度不足');
      return null;
    }
    
    const resistance = ntcTableData.readUInt32LE(resistanceOffset);
    return resistance;
  } catch (error) {
    console.error('从NTC表查找电阻值失败:', error);
    return null;
  }
};

// 从NTC表查找电阻值的函数
const lookupResistanceFromCache = () => {
  const temp = params.value.temp;
  const ntcIdx = params.value.ntcIdx;
  
  if (temp === null || temp === undefined || ntcIdx === null || ntcIdx === undefined) {
    autoNtcResistance.value = null;
    ntcResistance.value = null;
    return;
  }
  
  // 尝试从缓存中获取NTC表数据
  const cacheKey = `${props.channel}_${ntcIdx}`;
  const ntcTableData = store.ntcTableCache[cacheKey];
  
  if (ntcTableData) {
    // 温度值在UI中是°C单位，需要转换为0.1°C单位（乘以10）用于查找NTC表
    const tempIn01C = Math.round(temp * 10);
    const resistance = getResistanceFromNtcTable(ntcTableData, tempIn01C);
    if (resistance !== null) {
      autoNtcResistance.value = resistance;
      ntcResistance.value = resistance; // 自动更新NTC电阻值
    } else {
      autoNtcResistance.value = null;
      ntcResistance.value = null;
    }
  } else {
    autoNtcResistance.value = null;
    ntcResistance.value = null;
  }
};

// 监听温度和NTC表索引变化，自动从NTC表查找电阻值
watch([() => params.value.temp, () => params.value.ntcIdx], lookupResistanceFromCache, { immediate: true });

// 监听NTC表缓存变化，当缓存更新时重新查找电阻值
watch(() => {
  const ntcIdx = params.value.ntcIdx;
  if (ntcIdx === null || ntcIdx === undefined) {
    return null;
  }
  const cacheKey = `${props.channel}_${ntcIdx}`;
  return store.ntcTableCache[cacheKey];
}, (newTableData) => {
  if (newTableData) {
    // 缓存更新了，重新查找电阻值
    lookupResistanceFromCache();
  }
}, { deep: true });

// NTC电阻不允许手动修改，只能从NTC表自动获取
// 移除手动输入相关的监听逻辑

// 手动加载NTC表
const loadNtcTable = async () => {
  if (!protocol.isAvailable || !electron.isElectron) {
    console.warn('设备未连接或协议不可用');
    return;
  }
  
  const ntcIdx = params.value.ntcIdx;
  if (ntcIdx === null || ntcIdx === undefined) {
    console.warn('NTC表索引未设置');
    return;
  }
  
  try {
    const cacheKey = `${props.channel}_${ntcIdx}`;
    console.log(`加载通道 ${props.channel} 的NTC表 ${ntcIdx}...`);
    const result = await protocol.readNtcTable(ntcIdx, electron, (progress, status) => {
      if (progress % 50 === 0) {
        console.log(`NTC表 ${ntcIdx}: ${progress}% - ${status}`);
      }
    });
    
    if (result && result.fileData) {
      store.ntcTableCache[cacheKey] = result.fileData;
      console.log(`NTC表 ${ntcIdx} 加载成功，大小: ${result.fileSize} 字节`);
      
      // 重新触发电阻值查找
      const temp = params.value.temp;
      if (temp !== null && temp !== undefined) {
        const resistance = getResistanceFromNtcTable(result.fileData, temp);
        if (resistance !== null) {
          autoNtcResistance.value = resistance;
          ntcResistance.value = resistance;
        }
      }
    }
  } catch (error) {
    console.error(`加载NTC表失败:`, error);
  }
};

// 在组件挂载时从 store 初始化数据（只执行一次，避免覆盖用户输入）
onMounted(() => {
  if (isInitialized.value) {
    return; // 已经初始化过，不再执行
  }
  const channelData = store.channelData[props.channel];
  if (channelData) {
    // 只在输入框为空时才从 store 加载数据，避免覆盖用户输入
    if (params.value.temp === null || params.value.temp === undefined) {
      if (channelData.temp !== null && channelData.temp !== undefined) {
        params.value.temp = channelData.temp;
      }
    }
    if (params.value.res === null || params.value.res === undefined) {
      if (channelData.res !== null && channelData.res !== undefined) {
        params.value.res = channelData.res;
      }
    }
    if (params.value.refVolt === null || params.value.refVolt === undefined) {
      if (channelData.refVolt !== null && channelData.refVolt !== undefined) {
        params.value.refVolt = channelData.refVolt;
      }
    }
    if (params.value.ntcIdx === null || params.value.ntcIdx === undefined) {
      if (channelData.ntcIdx !== null && channelData.ntcIdx !== undefined) {
        params.value.ntcIdx = channelData.ntcIdx;
      }
    }
    isInitialized.value = true;
  }
});

// 计算电压: Vout = Vref * R_ntc / (R_up + R_ntc)
// 其中 R_up 是上拉电阻（params.res），R_ntc 是NTC电阻（使用ntcResistance，可能来自手动输入或自动获取）
const calculatedVoltage = computed(() => {
  const vref = params.value.refVolt; // 参考电压 (mV)
  const rUp = params.value.res; // 上拉电阻 (Ω)
  // 使用ntcResistance（优先手动输入，否则自动获取）
  const rNtc = ntcResistance.value;
  
  // 检查必要的参数是否存在
  if (vref === null || vref === undefined || vref <= 0) {
    return null;
  }
  if (rUp === null || rUp === undefined || rUp <= 0) {
    return null;
  }
  if (rNtc === null || rNtc === undefined || rNtc <= 0) {
    return null;
  }
  
  // 计算电压: Vout = Vref * R_ntc / (R_up + R_ntc)
  const totalResistance = rUp + rNtc;
  if (totalResistance === 0) {
    return null;
  }
  
  const vout = (vref * rNtc) / totalResistance;
  return vout;
});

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

// 一键设置整个通道的所有参数
const setAllParams = async () => {
  // 防止重复点击
  if (isSetting.value) {
    console.warn('设置操作正在进行中，请稍候...');
    return;
  }
  
  if (!protocol.isAvailable || !electron.isElectron) {
    console.warn('设备未连接或协议不可用');
    return;
  }
  
  // 验证所有必需的参数是否已填写
  const requiredParams = {
    temp: params.value.temp,
    res: params.value.res,
    refVolt: params.value.refVolt,
    ntcIdx: params.value.ntcIdx
  };
  
  // 检查是否有空值
  const missingParams = [];
  if (requiredParams.temp === null || requiredParams.temp === undefined) {
    missingParams.push('温度');
  }
  if (requiredParams.res === null || requiredParams.res === undefined) {
    missingParams.push('上拉电阻');
  }
  if (requiredParams.refVolt === null || requiredParams.refVolt === undefined) {
    missingParams.push('参考电压');
  }
  if (requiredParams.ntcIdx === null || requiredParams.ntcIdx === undefined) {
    missingParams.push('NTC表索引');
  }
  
  if (missingParams.length > 0) {
    console.warn(`请先填写以下参数：${missingParams.join('、')}`);
    return;
  }
  
  isSetting.value = true;
  
  // 添加超时保护，确保状态总是被重置（30秒超时）
  const timeoutId = setTimeout(() => {
    if (isSetting.value) {
      console.warn(`通道 ${props.channel + 1} 设置操作超时，强制重置状态`);
      isSetting.value = false;
    }
  }, 30000);
  
  let success = false;
  let errorMessage = null;
  
  try {
    // 依次设置所有参数
    // 1. 设置温度
    await protocol.setParam(props.channel, 'temp', requiredParams.temp, electron);
    await new Promise(resolve => setTimeout(resolve, 50));
    
    // 2. 设置上拉电阻
    await protocol.setParam(props.channel, 'res', requiredParams.res, electron);
    await new Promise(resolve => setTimeout(resolve, 50));
    
    // 3. 设置参考电压
    await protocol.setParam(props.channel, 'ref_volt', requiredParams.refVolt, electron);
    await new Promise(resolve => setTimeout(resolve, 50));
    
    // 4. 设置NTC表索引
    await protocol.setParam(props.channel, 'ntc_idx', requiredParams.ntcIdx, electron);
    await new Promise(resolve => setTimeout(resolve, 50));
    
    // 5. 更新所有通道的DAC输出（因为设备端总是更新所有4个通道）
    if (protocol.updateDacFromParam) {
      await protocol.updateDacFromParam(electron);
    }
    
    success = true;
    console.log(`通道 ${props.channel + 1} 所有参数设置成功`);
  } catch (error) {
    errorMessage = error.message;
    console.error(`设置通道 ${props.channel + 1} 参数失败:`, error);
    // 错误信息已记录到控制台，不显示 alert 避免阻塞界面
  } finally {
    // 清除超时定时器
    clearTimeout(timeoutId);
    // 先重置状态，确保界面可以立即响应
    isSetting.value = false;
    console.log(`通道 ${props.channel + 1} 设置操作完成，状态已重置`);
    
    // 等待 Vue 更新完成，确保状态已经更新到界面
    await nextTick();
  }
};

</script>

<style scoped>
.gradient-header {
  background: linear-gradient(135deg, #0d6efd, #764ba2);
}
</style>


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
        <button @click="updateDacFromParam" class="btn btn-warning btn-sm mr-2">
          更新所有通道DAC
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
          v-for="ch in channelCount" 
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
          <div>
            <label class="form-label">设备序列号代码 (SNCode)</label>
            <div class="flex gap-2">
              <input 
                type="text" 
                v-model="snCodeDisplay"
                placeholder="0x4E544304"
                class="form-control"
                @input="parseSnCode"
              >
              <button @click="setSnCode" class="btn btn-primary btn-sm">
                设置
              </button>
            </div>
            <div class="text-xs text-gray-500 mt-1">
              格式: 0x4E544304 (NTC + 4通道) 或 0x4E544308 (NTC + 8通道)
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
import { ref, computed, onMounted, onUnmounted, watch } from 'vue';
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
const snCode = ref(0);
const snCodeDisplay = ref('0x00000000');
const dacValues = ref({ a: 0, b: 0, c: 0, d: 0 });

// 根据SNCode计算通道数（SNCode的低4位表示通道数）
const channelCount = computed(() => {
  if (snCode.value === 0) {
    return 8; // 未获取到SNCode时，默认8通道
  }
  const channelNum = snCode.value & 0x0F; // 取低4位
  // 验证通道数是否有效（4或8）
  if (channelNum === 4 || channelNum === 8) {
    return channelNum;
  }
  // 如果通道数无效，默认返回8
  return 8;
});

// 同步通道数到store，供自动刷新使用
watch(channelCount, (newVal) => {
  store.channelCount = newVal;
}, { immediate: true });

// 日志函数
const onLog = (message, type = 'info') => {
  if (type === 'error') {
    console.error(message);
  } else {
    console.log(message);
  }
};

// 只刷新NTC表索引参数
const refreshNtcTableIndices = async () => {
  if (!isConnected.value || !protocol.isAvailable || !electron.isElectron) {
    return;
  }
  try {
    const PROTOCOL = protocol.PROTOCOL;
    const ProtocolHelper = protocol.ProtocolHelper;
    if (!PROTOCOL || !ProtocolHelper) {
      return;
    }
    
    const maxChannels = channelCount.value > 0 ? channelCount.value : 8;
    for (let ch = 0; ch < maxChannels; ch++) {
      try {
        const ntcIdxType = PROTOCOL.PARAM_TYPE_CH0_NTC_IDX + ch;
        const data = Buffer.from([ntcIdxType]);
        const response = await protocol.sendCommand(PROTOCOL.CMD_GET_PARAM, data, 300, electron);
        const parsed = ProtocolHelper.parseGetParamResponse(response.data);
        if (parsed && parsed.status === PROTOCOL.STATUS_SUCCESS) {
          // 更新store中的NTC表索引
          if (!store.channelData[ch]) {
            store.channelData[ch] = {};
          }
          store.channelData[ch].ntcIdx = parsed.value;
        }
      } catch (error) {
        console.warn(`获取通道 ${ch} 的NTC表索引失败:`, error);
      }
    }
  } catch (error) {
    console.error('刷新NTC表索引失败:', error);
  }
};

const refreshAll = async () => {
  if (!isConnected.value || !protocol.isAvailable || !electron.isElectron) {
    console.warn('设备未连接或协议不可用');
    return;
  }
  try {
    // 按顺序获取参数：
    // 1. 先获取SNCode，确定通道数
    await refreshSnCode();
    
    // 2. 获取NTC表索引参数
    if (channelCount.value > 0) {
      await refreshNtcTableIndices();
      
      // 3. 加载所有通道的NTC表
      await loadAllNtcTables();
      
      // 4. 最后获取其他所有参数
      await protocol.refreshAllParams(electron, onLog, channelCount.value);
    } else {
      console.warn('通道数未确定，无法刷新参数');
    }
  } catch (error) {
    console.error('刷新所有参数失败:', error);
  }
};

const loadAllNtcTables = async () => {
  if (!isConnected.value || !protocol.isAvailable || !electron.isElectron) {
    return;
  }
  try {
    const maxChannels = channelCount.value > 0 ? channelCount.value : 8;
    const loadedTables = new Set(); // 记录已加载的表ID，避免重复加载
    let needLoad = false; // 标记是否需要从设备加载
    
    // 第一遍检查：确定哪些表需要加载
    for (let ch = 0; ch < maxChannels; ch++) {
      const channelData = store.channelData[ch];
      if (!channelData || channelData.ntcIdx === null || channelData.ntcIdx === undefined) {
        continue;
      }
      
      const ntcTableId = channelData.ntcIdx;
      const cacheKey = `${ch}_${ntcTableId}`;
      
      // 如果已经加载过这个表，跳过
      if (store.ntcTableCache[cacheKey]) {
        continue;
      }
      
      // 如果这个表ID已经被其他通道加载过，直接复用
      if (loadedTables.has(ntcTableId)) {
        // 查找已加载的表数据
        for (let otherCh = 0; otherCh < ch; otherCh++) {
          const otherKey = `${otherCh}_${ntcTableId}`;
          if (store.ntcTableCache[otherKey]) {
            store.ntcTableCache[cacheKey] = store.ntcTableCache[otherKey];
            break;
          }
        }
        continue;
      }
      
      // 标记需要加载
      needLoad = true;
      loadedTables.add(ntcTableId);
    }
    
    // 如果所有表都已经在缓存中，直接返回
    if (!needLoad) {
      console.log('所有NTC表已在缓存中，跳过加载');
      return;
    }
    
    // 第二遍：只加载缺失的表
    for (let ch = 0; ch < maxChannels; ch++) {
      const channelData = store.channelData[ch];
      if (!channelData || channelData.ntcIdx === null || channelData.ntcIdx === undefined) {
        continue;
      }
      
      const ntcTableId = channelData.ntcIdx;
      const cacheKey = `${ch}_${ntcTableId}`;
      
      // 如果已经加载过这个表，跳过
      if (store.ntcTableCache[cacheKey]) {
        continue;
      }
      
      // 如果这个表ID已经被其他通道加载过，直接复用
      let foundInCache = false;
      for (let otherCh = 0; otherCh < maxChannels; otherCh++) {
        if (otherCh === ch) continue;
        const otherChannelData = store.channelData[otherCh];
        if (otherChannelData && otherChannelData.ntcIdx === ntcTableId) {
          const otherKey = `${otherCh}_${ntcTableId}`;
          if (store.ntcTableCache[otherKey]) {
            store.ntcTableCache[cacheKey] = store.ntcTableCache[otherKey];
            foundInCache = true;
            break;
          }
        }
      }
      if (foundInCache) {
        continue;
      }
      
      // 只加载不在缓存中的表
      try {
        console.log(`加载通道 ${ch} 的NTC表 ${ntcTableId}...`);
        const result = await protocol.readNtcTable(ntcTableId, electron, (progress, status) => {
          if (progress % 20 === 0) {
            console.log(`通道 ${ch} NTC表 ${ntcTableId}: ${progress}% - ${status}`);
          }
        });
        
        if (result && result.fileData) {
          // 为所有使用该表的通道设置缓存
          for (let cacheCh = 0; cacheCh < maxChannels; cacheCh++) {
            const cacheChannelData = store.channelData[cacheCh];
            if (cacheChannelData && cacheChannelData.ntcIdx === ntcTableId) {
              const cacheChKey = `${cacheCh}_${ntcTableId}`;
              if (!store.ntcTableCache[cacheChKey]) {
                store.ntcTableCache[cacheChKey] = result.fileData;
              }
            }
          }
          console.log(`NTC表 ${ntcTableId} 加载成功，大小: ${result.fileSize} 字节`);
        }
      } catch (error) {
        console.warn(`加载通道 ${ch} 的NTC表 ${ntcTableId} 失败:`, error.message);
      }
    }
  } catch (error) {
    console.error('加载NTC表失败:', error);
  }
};

const refreshSnCode = async () => {
  if (!isConnected.value || !protocol.isAvailable || !electron.isElectron) {
    return;
  }
  try {
    const PROTOCOL = protocol.PROTOCOL;
    const ProtocolHelper = protocol.ProtocolHelper;
    if (!PROTOCOL || !ProtocolHelper) {
      return;
    }
    const data = Buffer.from([PROTOCOL.PARAM_TYPE_SN_CODE]);
    const response = await protocol.sendCommand(PROTOCOL.CMD_GET_PARAM, data, 300, electron);
    const parsed = ProtocolHelper.parseGetParamResponse(response.data);
    if (parsed && parsed.status === PROTOCOL.STATUS_SUCCESS) {
      snCode.value = parsed.value;
      snCodeDisplay.value = `0x${parsed.value.toString(16).toUpperCase().padStart(8, '0')}`;
      console.log(`SNCode获取成功: ${snCodeDisplay.value}, 通道数: ${channelCount.value}`);
    }
  } catch (error) {
    console.error('刷新SNCode失败:', error);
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

const parseSnCode = () => {
  const str = snCodeDisplay.value.trim();
  if (str.startsWith('0x') || str.startsWith('0X')) {
    const value = parseInt(str, 16);
    if (!isNaN(value)) {
      snCode.value = value;
    }
  } else {
    const value = parseInt(str, 10);
    if (!isNaN(value)) {
      snCode.value = value;
      snCodeDisplay.value = `0x${value.toString(16).toUpperCase().padStart(8, '0')}`;
    }
  }
};

const setSnCode = async () => {
  if (!isConnected.value || !protocol.isAvailable || !electron.isElectron) {
    console.warn('设备未连接或协议不可用');
    return;
  }
  
  parseSnCode();
  
  if (snCode.value === 0 || isNaN(snCode.value)) {
    console.error('SNCode值无效，请输入有效的十六进制或十进制数值');
    return;
  }
  
  try {
    const PROTOCOL = protocol.PROTOCOL;
    if (!PROTOCOL) {
      console.error('无法获取协议常量');
      return;
    }
    
    if (protocol.setSystemParam) {
      await protocol.setSystemParam(PROTOCOL.PARAM_TYPE_SN_CODE, snCode.value, electron);
      console.log(`SNCode设置成功: ${snCodeDisplay.value}`);
      // 成功时不显示 alert，避免阻塞界面
    } else {
      console.error('setSystemParam方法不可用');
    }
  } catch (error) {
    console.error(`设置SNCode失败: ${error.message}`);
    // 错误信息已记录到控制台，不显示 alert 避免阻塞界面
  }
};

const saveParams = async () => {
  if (!isConnected.value) {
    console.warn('请先连接设备');
    return;
  }
  
  if (!protocol.isAvailable) {
    console.error('协议模块未加载，请检查应用配置');
    return;
  }
  
  if (!electron.isElectron) {
    console.warn('当前环境不支持串口通信');
    return;
  }
  
  if (!protocol.saveParams) {
    console.error('保存参数功能不可用，请检查协议版本');
    return;
  }
  
  try {
    await protocol.saveParams(electron);
    console.log('参数保存成功');
    // 成功时不显示 alert，避免阻塞界面
  } catch (error) {
    console.error(`保存参数失败: ${error.message}`);
    // 错误信息已记录到控制台，不显示 alert 避免阻塞界面
  }
};

const updateDacFromParam = async () => {
  if (!isConnected.value) {
    console.warn('请先连接设备');
    return;
  }
  
  if (!protocol.isAvailable) {
    console.error('协议模块未加载，请检查应用配置');
    return;
  }
  
  if (!electron.isElectron) {
    console.warn('当前环境不支持串口通信');
    return;
  }
  
  if (!protocol.updateDacFromParam) {
    console.error('更新DAC功能不可用，请检查协议版本');
    return;
  }
  
  try {
    // 更新所有4个通道
    await protocol.updateDacFromParam(electron);
    console.log('DAC更新成功');
    // 成功时不显示 alert，避免阻塞界面
  } catch (error) {
    console.error(`更新DAC失败: ${error.message}`);
    // 错误信息已记录到控制台，不显示 alert 避免阻塞界面
  }
};

// 监听连接状态，连接后按顺序获取参数
watch(isConnected, async (newVal, oldVal) => {
  // 只在连接状态真正变化时执行，避免组件重新创建时重复执行
  if (newVal && newVal !== oldVal) {
    // 按顺序获取参数：
    // 1. 先获取SNCode，确定通道数
    await refreshSnCode();
    
    // 2. 获取NTC表索引参数（只获取NTC表索引，不获取其他参数）
    if (channelCount.value > 0) {
      await refreshNtcTableIndices();
      
      // 3. 加载所有通道的NTC表（如果缓存中已有则跳过）
      await loadAllNtcTables();
      
      // 4. 最后获取其他所有参数
      await protocol.refreshAllParams(electron, onLog, channelCount.value);
    }
  } else if (!newVal && newVal !== oldVal) {
    // 断开连接时重置SNCode和NTC表缓存
    snCode.value = 0;
    snCodeDisplay.value = '0x00000000';
    store.ntcTableCache = {};
  }
});

// 组件挂载时如果已连接且缓存为空，才加载数据
onMounted(async () => {
  if (isConnected.value) {
    // 如果SNCode未获取，先获取SNCode
    if (snCode.value === 0) {
      await refreshSnCode();
    }
    // 如果NTC表缓存为空，才加载NTC表
    if (channelCount.value > 0 && Object.keys(store.ntcTableCache || {}).length === 0) {
      await refreshNtcTableIndices();
      await loadAllNtcTables();
    }
  }
});

// 组件卸载时停止自动刷新
onUnmounted(() => {
  if (store.autoRefreshEnabled) {
    stopAutoRefresh();
  }
});
</script>


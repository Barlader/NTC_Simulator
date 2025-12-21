<template>
  <div class="card h-full flex flex-col">
    <div class="card-header">
      <h4 class="text-lg font-semibold flex items-center gap-2">
        <span 
          :class="[
            'w-3 h-3 rounded-full',
            isConnected ? 'bg-green-500 animate-pulse' : 'bg-red-500'
          ]"
        ></span>
        设备连接
      </h4>
    </div>
    <div class="card-body flex-1 flex flex-col gap-5">
      <!-- 连接设置 -->
      <div class="flex-shrink-0">
        <div class="mb-4">
          <label class="form-label">串口</label>
          <select 
            v-model="selectedPort" 
            :disabled="isConnected"
            class="form-control"
          >
            <option value="">选择串口</option>
            <option v-for="port in ports" :key="port.path" :value="port.path">
              {{ port.path }} - {{ port.manufacturer || 'Unknown' }}
            </option>
          </select>
        </div>
        <div class="mb-4">
          <label class="form-label">波特率</label>
          <select 
            v-model="baudRate" 
            :disabled="isConnected"
            class="form-control"
          >
            <option value="9600">9600</option>
            <option value="19200">19200</option>
            <option value="38400">38400</option>
            <option value="57600">57600</option>
            <option value="115200">115200</option>
          </select>
        </div>
        <button 
          @click="toggleConnection"
          :class="[
            'btn w-full',
            isConnected ? 'btn-danger' : 'btn-primary'
          ]"
        >
          {{ isConnected ? '断开' : '连接' }}
        </button>
      </div>

      <!-- 调试输出 -->
      <div class="flex-1 flex flex-col min-h-[200px]">
        <div class="flex justify-between items-center mb-2">
          <h4 class="text-lg font-semibold">调试输出</h4>
          <label class="flex items-center gap-2 cursor-pointer">
            <input 
              type="checkbox" 
              v-model="showDebug"
              class="form-check-input"
            >
            <span class="text-sm">显示DEBUG信息</span>
          </label>
        </div>
        <textarea 
          v-model="debugLog"
          readonly
          class="flex-1 font-mono text-xs bg-gray-900 text-gray-100 p-3 rounded border border-gray-700 resize-none"
        ></textarea>
        <div class="flex justify-between items-center mt-2">
          <label class="flex items-center gap-2 cursor-pointer">
            <input 
              type="checkbox" 
              v-model="autoScroll"
              class="form-check-input"
            >
            <span class="text-sm">自动滚动</span>
          </label>
          <button @click="clearLog" class="btn btn-secondary btn-sm">
            清除日志
          </button>
        </div>
      </div>
    </div>
  </div>
</template>

<script setup>
import { ref, onMounted, watch } from 'vue';
import { useElectron } from '../composables/useElectron';
import { useProtocol } from '../composables/useProtocol';
import { useAppStore, stopAutoRefresh } from '../stores/appStore';

const electron = useElectron();
const store = useAppStore();

const ports = ref([]);
const selectedPort = ref('');
const baudRate = ref(115200);
const isConnected = ref(false);
const debugLog = ref('');
const autoScroll = ref(true);
const showDebug = ref(false);

const appendLog = (message) => {
  debugLog.value += message + '\n';
  if (autoScroll.value) {
    // Auto scroll to bottom
    setTimeout(() => {
      const textarea = document.querySelector('textarea');
      if (textarea) {
        textarea.scrollTop = textarea.scrollHeight;
      }
    }, 0);
  }
};

const logInfo = (message) => {
  const timestamp = new Date().toLocaleTimeString();
  appendLog(`[${timestamp}] [INFO] ${message}`);
};

const logError = (message) => {
  const timestamp = new Date().toLocaleTimeString();
  appendLog(`[${timestamp}] [ERROR] ${message}`);
};

const logDebug = (message) => {
  // Only show DEBUG messages if showDebug is enabled
  if (!showDebug.value) {
    return;
  }
  const timestamp = new Date().toLocaleTimeString();
  appendLog(`[${timestamp}] [DEBUG] ${message}`);
};

// 导出日志函数供协议处理器使用
const logger = {
  info: logInfo,
  error: logError,
  debug: logDebug
};

// 使用单例模式：如果store中已有protocol实例，则复用；否则创建新实例
let protocol;
if (store.protocolInstance) {
  protocol = store.protocolInstance;
} else {
  protocol = useProtocol(store, logger);
  store.protocolInstance = protocol;
}

const loadPorts = async () => {
  if (!electron.isElectron) return;
  try {
    ports.value = await electron.getPorts();
  } catch (error) {
    logError(`加载串口失败: ${error.message}`);
  }
};

const toggleConnection = async () => {
  if (isConnected.value) {
    await disconnect();
  } else {
    await connect();
  }
};

const connect = async () => {
  if (!selectedPort.value) {
    logError('请选择串口');
    return;
  }
  
  try {
    await electron.openPort(selectedPort.value, baudRate.value);
    isConnected.value = true;
    store.isConnected = true;
    store.currentPort = selectedPort.value;
    store.currentBaudRate = baudRate.value;
    logInfo('设备连接成功');
    
    // 连接成功后，延迟500ms后刷新所有参数
    if (protocol.isAvailable) {
      setTimeout(async () => {
        try {
          await protocol.refreshAllParams(electron, (msg, type = 'info') => {
            if (type === 'error') {
              logError(msg);
            } else {
              logInfo(msg);
            }
          });
        } catch (error) {
          logError(`刷新参数失败: ${error.message}`);
        }
      }, 500);
    }
  } catch (error) {
    logError(`连接失败: ${error.message}`);
  }
};

const disconnect = async () => {
  try {
    // 停止自动刷新
    stopAutoRefresh();
    await electron.closePort();
    isConnected.value = false;
    store.isConnected = false;
    store.currentPort = null;
    logInfo('设备已断开');
  } catch (error) {
    logError(`断开失败: ${error.message}`);
  }
};

const clearLog = () => {
  debugLog.value = '';
};

// Sync showDebug with store
watch(showDebug, (value) => {
  store.showDebug = value;
});

// Initialize showDebug from store
onMounted(() => {
  // Load showDebug state from store (default to false)
  showDebug.value = store.showDebug || false;
  
  loadPorts();
  
  if (electron.isElectron && protocol.isAvailable) {
    // 处理串口数据，传递给协议处理器
    electron.onSerialData((frame) => {
      // 传递给协议处理器（frame.data 可能是 Array，由协议处理器统一处理）
      protocol.handleSerialData(frame, electron);
      
      logInfo(`收到数据: CMD=0x${frame.cmd.toString(16).padStart(2, '0')}`);
    });
    
    // 处理ASCII字符（下位机打印信息）
    electron.onSerialAscii((asciiString) => {
      // 显示ASCII字符，使用特殊的格式以区分协议日志
      const timestamp = new Date().toLocaleTimeString();
      appendLog(`[${timestamp}] [DEVICE] ${asciiString}`);
    });
    
    electron.onSerialError((error) => {
      logError(`串口错误: ${error}`);
    });
    
    electron.onSerialClosed(() => {
      // 停止自动刷新
      stopAutoRefresh();
      isConnected.value = false;
      store.isConnected = false;
      logInfo('串口已关闭');
    });
  }
});
</script>


<template>
  <div class="h-full p-5">
    <div class="mb-4">
      <h3 class="text-lg font-semibold mb-2">NTC表导出</h3>
      <p class="text-sm text-gray-600 mb-4">从设备读取NTC表并导出为BIN文件</p>
    </div>
    <div class="mb-4">
      <label class="form-label">NTC 表 ID (0-9)</label>
      <input 
        type="number" 
        v-model.number="ntcTableId" 
        min="0" 
        max="9" 
        class="form-control"
        :disabled="isExporting"
      >
      <p class="text-sm text-gray-500 mt-1">选择要导出的NTC表索引</p>
    </div>
    <div class="flex gap-2 mb-4">
      <button 
        @click="exportNtcTable" 
        :disabled="isExporting || ntcTableId < 0 || ntcTableId > 9"
        class="btn btn-success"
      >
        {{ isExporting ? '导出中...' : '导出NTC表 (BIN)' }}
      </button>
    </div>
    <!-- 进度条 -->
    <div v-if="isExporting" class="mb-4">
      <div class="flex justify-between items-center mb-2">
        <span class="text-sm font-medium text-gray-700">{{ exportProgressText }}</span>
        <span class="text-sm text-gray-600">{{ exportProgress }}%</span>
      </div>
      <div class="h-3 bg-gray-200 rounded-full overflow-hidden">
        <div 
          class="h-full bg-blue-600 transition-all duration-300"
          :style="{ width: `${exportProgress}%` }"
        ></div>
      </div>
    </div>
    <!-- 状态信息 -->
    <div v-if="exportStatus" class="mb-2">
      <div class="text-sm font-medium" :class="exportStatus.includes('成功') ? 'text-green-600' : exportStatus.includes('失败') ? 'text-red-600' : 'text-blue-600'">
        {{ exportStatus }}
      </div>
    </div>
    <!-- 调试信息 -->
    <div v-if="debugMessages.length > 0" class="mt-4">
      <div class="flex justify-between items-center mb-2">
        <span class="text-sm font-medium text-gray-700">导出过程</span>
        <button 
          @click="clearDebugMessages" 
          class="text-xs text-gray-500 hover:text-gray-700"
        >
          清除
        </button>
      </div>
      <div class="bg-gray-50 border border-gray-200 rounded p-3 max-h-48 overflow-y-auto">
        <div 
          v-for="(msg, index) in debugMessages" 
          :key="index"
          class="text-xs font-mono mb-1"
          :class="msg.type === 'error' ? 'text-red-600' : msg.type === 'success' ? 'text-green-600' : 'text-gray-700'"
        >
          <span class="text-gray-500">[{{ msg.time }}]</span> {{ msg.message }}
        </div>
      </div>
    </div>
  </div>
</template>

<script setup>
import { ref } from 'vue';
import { useAppStore } from '../stores/appStore';
import { useElectron } from '../composables/useElectron';
import { useProtocol } from '../composables/useProtocol';

const store = useAppStore();
const electron = useElectron();

// 使用单例模式：复用store中的protocol实例
if (!store.protocolInstance) {
  store.protocolInstance = useProtocol(store, null);
}
const protocol = store.protocolInstance;

const ntcTableId = ref(0);
const isExporting = ref(false);
const exportProgress = ref(0);
const exportProgressText = ref('');
const exportStatus = ref('');
const debugMessages = ref([]);
const exportedFileData = ref(null);

// 添加调试消息
const addDebugMessage = (message, type = 'info') => {
  const time = new Date().toLocaleTimeString();
  debugMessages.value.push({ time, message, type });
  // 限制消息数量，最多保留50条
  if (debugMessages.value.length > 50) {
    debugMessages.value.shift();
  }
};

// 清除调试消息
const clearDebugMessages = () => {
  debugMessages.value = [];
};

// 更新进度
const updateProgress = (progress, text) => {
  exportProgress.value = progress;
  exportProgressText.value = text;
  addDebugMessage(text, 'info');
};

const exportNtcTable = async () => {
  if (!electron.isElectron) {
    exportStatus.value = '错误: Electron环境不可用';
    addDebugMessage('错误: Electron环境不可用', 'error');
    return;
  }

  if (!store.isConnected || !protocol.isAvailable) {
    exportStatus.value = '错误: 设备未连接';
    addDebugMessage('错误: 设备未连接', 'error');
    return;
  }

  if (ntcTableId.value < 0 || ntcTableId.value > 9) {
    exportStatus.value = '错误: NTC表ID必须在0-9范围内';
    addDebugMessage('错误: NTC表ID无效', 'error');
    return;
  }

  isExporting.value = true;
  exportProgress.value = 0;
  exportStatus.value = '准备导出NTC表...';
  debugMessages.value = [];
  exportedFileData.value = null;
  addDebugMessage(`开始导出NTC表 ${ntcTableId.value}`, 'info');

  try {
    // 从设备读取NTC表
    const result = await protocol.readNtcTable(
      ntcTableId.value,
      electron,
      (progress, status) => {
        exportProgress.value = progress;
        exportProgressText.value = status;
        addDebugMessage(status, 'info');
      }
    );
    
    if (result.success) {
      exportedFileData.value = result.fileData;
      addDebugMessage(`NTC表读取完成，文件大小: ${result.fileSize} 字节`, 'success');
      
      // 自动保存文件
      updateProgress(95, '保存文件到磁盘...');
      addDebugMessage('正在保存文件...', 'info');
      
      const timestamp = new Date().toISOString().replace(/[:.]/g, '-');
      const filename = `ntc_table_${ntcTableId.value}_${timestamp}.bin`;
      
      // 使用electron的saveBinary方法保存
      const saveResult = await electron.saveBinary(result.fileData, filename);
      
      updateProgress(100, '文件保存完成');
      
      if (saveResult && saveResult.success) {
        exportStatus.value = `NTC表已成功导出到: data/${filename}`;
        addDebugMessage(`文件已保存: ${saveResult.filePath || filename}`, 'success');
        addDebugMessage(`导出成功！NTC表 ${ntcTableId.value}，大小: ${result.fileSize} 字节`, 'success');
      } else {
        exportStatus.value = '文件保存失败';
        addDebugMessage(`文件保存失败: ${saveResult?.error || '未知错误'}`, 'error');
      }
    } else {
      exportStatus.value = 'NTC表读取失败';
      addDebugMessage('NTC表读取失败', 'error');
    }
  } catch (error) {
    console.error('导出NTC表失败:', error);
    exportStatus.value = `导出失败: ${error.message}`;
    addDebugMessage(`导出失败: ${error.message}`, 'error');
    exportProgress.value = 0;
  } finally {
    isExporting.value = false;
    // 延迟重置进度，让用户看到完成状态
    setTimeout(() => {
      if (!isExporting.value) {
        exportProgress.value = 0;
        exportProgressText.value = '';
      }
    }, 2000);
  }
};
</script>




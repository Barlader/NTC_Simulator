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
      <button 
        @click="exportNtcTableToExcel" 
        :disabled="isExporting || ntcTableId < 0 || ntcTableId > 9 || !exportedFileData"
        class="btn btn-primary"
      >
        导出为Excel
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

/**
 * 解析NTC表BIN文件并转换为Excel格式
 * @param {Buffer} binData - NTC表BIN文件数据
 * @returns {Object} Excel工作簿对象
 */
const parseNtcTableBin = (binData) => {
  if (!binData || binData.length < 18) {
    throw new Error('NTC表数据长度不足');
  }
  
  // 检查magic code (0xAA55)
  const magic = binData.readUInt16LE(0);
  if (magic !== 0xAA55) {
    throw new Error(`NTC表magic code无效: 0x${magic.toString(16)}`);
  }
  
  // 读取表名称 (12 bytes, offset 2-13)
  const nameBuffer = binData.slice(2, 14);
  const tableName = nameBuffer.toString('utf8').replace(/\0/g, '').trim() || 'NTC_TABLE';
  
  // 读取start_temp和step_sum (little endian, int16_t)
  const startTemp = binData.readInt16LE(14);
  const stepSum = binData.readInt16LE(16);
  
  // 读取电阻值数组
  const resistanceData = [];
  const resistanceOffset = 18;
  
  for (let i = 0; i < stepSum; i++) {
    const offset = resistanceOffset + (i * 4);
    if (offset + 4 > binData.length) {
      break;
    }
    const resistance = binData.readUInt32LE(offset);
    const temperature = startTemp + i;
    resistanceData.push({
      '温度 (°C)': temperature,
      '电阻值 (Ω)': resistance
    });
  }
  
  return {
    tableName,
    startTemp,
    stepSum,
    data: resistanceData
  };
};

/**
 * 导出NTC表为Excel文件
 */
const exportNtcTableToExcel = async () => {
  if (!exportedFileData.value) {
    exportStatus.value = '错误: 请先导出NTC表 (BIN)';
    addDebugMessage('错误: 没有可用的NTC表数据', 'error');
    return;
  }
  
  try {
    // 动态导入xlsx库
    let XLSX;
    try {
      XLSX = await import('xlsx');
    } catch (importError) {
      exportStatus.value = '错误: xlsx库未安装，请运行 npm install xlsx';
      addDebugMessage('错误: 无法导入xlsx库', 'error');
      return;
    }
    
    addDebugMessage('开始转换NTC表为Excel格式...', 'info');
    
    // 解析BIN文件
    const parsed = parseNtcTableBin(exportedFileData.value);
    
    // 创建工作簿
    const wb = XLSX.utils.book_new();
    
    // 创建数据工作表
    const ws = XLSX.utils.json_to_sheet(parsed.data);
    XLSX.utils.book_append_sheet(wb, ws, 'NTC表数据');
    
    // 创建信息工作表
    const infoData = [
      ['表名称', parsed.tableName],
      ['起始温度 (°C)', parsed.startTemp],
      ['数据点数', parsed.stepSum],
      ['温度范围', `${parsed.startTemp}°C ~ ${parsed.startTemp + parsed.stepSum - 1}°C`]
    ];
    const infoWs = XLSX.utils.aoa_to_sheet(infoData);
    XLSX.utils.book_append_sheet(wb, infoWs, '表信息');
    
    // 生成Excel文件
    const excelBuffer = XLSX.write(wb, { type: 'array', bookType: 'xlsx' });
    
    // 保存文件
    const timestamp = new Date().toISOString().replace(/[:.]/g, '-');
    const filename = `ntc_table_${ntcTableId.value}_${timestamp}.xlsx`;
    
    // 使用electron的saveBinary方法保存
    const saveResult = await electron.saveBinary(Buffer.from(excelBuffer), filename);
    
    if (saveResult && saveResult.success) {
      exportStatus.value = `Excel文件已成功导出到: data/${filename}`;
      addDebugMessage(`Excel文件已保存: ${saveResult.filePath || filename}`, 'success');
      addDebugMessage(`转换成功！包含 ${parsed.stepSum} 条数据`, 'success');
    } else {
      exportStatus.value = 'Excel文件保存失败';
      addDebugMessage(`Excel文件保存失败: ${saveResult?.error || '未知错误'}`, 'error');
    }
  } catch (error) {
    console.error('导出Excel失败:', error);
    exportStatus.value = `导出Excel失败: ${error.message}`;
    addDebugMessage(`导出Excel失败: ${error.message}`, 'error');
  }
};
</script>




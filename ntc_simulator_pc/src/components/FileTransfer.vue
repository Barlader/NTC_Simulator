<template>
  <div class="h-full p-5">
    <div class="mb-4">
      <label class="form-label">文件类型</label>
      <select v-model="fileType" class="form-control">
        <option value="1">NTC 表文件</option>
        <option value="2">固件文件</option>
      </select>
    </div>
    <div v-if="fileType === '1'" class="mb-4">
      <label class="form-label">文件 ID (NTC 表索引 0-9)</label>
      <input 
        type="number" 
        v-model.number="fileId" 
        min="0" 
        max="9" 
        class="form-control"
      >
      <p class="text-sm text-gray-500 mt-1">NTC 表文件 ID，范围：0-9</p>
    </div>
    <div v-if="fileType === '2'" class="mb-4">
      <label class="form-label">文件 ID (固件使用 255)</label>
      <input 
        type="number" 
        v-model.number="fileId" 
        min="0" 
        max="255" 
        class="form-control"
        readonly
      >
      <p class="text-sm text-gray-500 mt-1">固件文件 ID 固定为 255 (0xFF)</p>
    </div>
    <div class="mb-4">
      <label class="form-label">选择文件</label>
      <input type="file" @change="handleFileSelect" class="form-control" accept=".csv,.bin">
      <p class="text-sm text-gray-500 mt-1">支持 CSV 和 BIN 文件格式</p>
    </div>
    <!-- CSV转换区域 -->
    <div v-if="isCsvFile" class="mb-4 p-4 bg-blue-50 rounded border border-blue-200">
      <h3 class="text-sm font-semibold mb-2 text-blue-800">CSV 文件转换</h3>
      <div class="mb-3">
        <label class="form-label text-sm">表名称 (最多11个字符)</label>
        <input 
          type="text" 
          v-model="tableName" 
          maxlength="11"
          class="form-control"
          placeholder="例如: NTC_TABLE"
        >
        <p class="text-xs text-gray-500 mt-1">用于标识NTC表格的名称</p>
      </div>
      <div class="flex gap-2">
        <button 
          @click="convertCsvToBin" 
          :disabled="!selectedFile || isConverting"
          class="btn btn-success text-sm"
        >
          {{ isConverting ? '转换中...' : '转换为 BIN 文件' }}
        </button>
        <button 
          v-if="convertedBinFile"
          @click="downloadBinFile" 
          class="btn btn-info text-sm"
        >
          下载 BIN 文件
        </button>
      </div>
      <div v-if="convertStatus" class="mt-2 text-sm" :class="convertStatus.includes('成功') ? 'text-green-600' : 'text-red-600'">
        {{ convertStatus }}
      </div>
    </div>
    <div class="mb-4 flex gap-2">
      <button 
        @click="startTransfer" 
        :disabled="!selectedFile || isTransferring"
        class="btn btn-primary"
      >
        开始传输
      </button>
      <button 
        @click="cancelTransfer" 
        :disabled="!isTransferring"
        class="btn btn-secondary"
      >
        取消传输
      </button>
    </div>
    <div class="mb-4">
      <div class="h-2 bg-gray-200 rounded-full overflow-hidden">
        <div 
          class="h-full bg-blue-600 transition-all"
          :style="{ width: `${transferProgress}%` }"
        ></div>
      </div>
    </div>
    <div v-if="transferStatus" class="text-sm text-gray-600">
      {{ transferStatus }}
    </div>
  </div>
</template>

<script setup>
import { ref, watch, computed } from 'vue';
import { useAppStore } from '../stores/appStore';
import { useProtocol } from '../composables/useProtocol';
import { useElectron } from '../composables/useElectron';
import { csvFileToBin } from '../utils/csvToBin';

const store = useAppStore();
const electron = useElectron();

// 使用单例模式：复用store中的protocol实例
if (!store.protocolInstance) {
  store.protocolInstance = useProtocol(store, null);
}
const protocol = store.protocolInstance;

const fileType = ref('1');
const fileId = ref(0);
const selectedFile = ref(null);
const isTransferring = ref(false);
const transferProgress = ref(0);
const transferStatus = ref('');
const tableName = ref('NTC_TABLE');
const isConverting = ref(false);
const convertStatus = ref('');
const convertedBinFile = ref(null);
let currentTransferCancel = null;

// 检测是否为CSV文件
const isCsvFile = computed(() => {
  if (!selectedFile.value) return false;
  const fileName = selectedFile.value.name.toLowerCase();
  return fileName.endsWith('.csv');
});

// 监听文件类型变化，自动设置 file_id
watch(() => fileType.value, (newType) => {
  if (newType === '1') {
    // NTC 表文件，默认使用 ID 0
    fileId.value = 0;
  } else if (newType === '2') {
    // 固件文件，固定使用 ID 255 (0xFF)
    fileId.value = 255;
  }
}, { immediate: true });

const handleFileSelect = (event) => {
  selectedFile.value = event.target.files[0];
  transferProgress.value = 0;
  transferStatus.value = '';
  convertStatus.value = '';
  convertedBinFile.value = null;
  
  // 如果是CSV文件，自动设置表名（基于文件名）
  if (isCsvFile.value && selectedFile.value) {
    const fileName = selectedFile.value.name.replace(/\.csv$/i, '').toUpperCase();
    tableName.value = fileName.substring(0, 11) || 'NTC_TABLE';
  }
};

// 转换CSV到BIN
const convertCsvToBin = async () => {
  if (!selectedFile.value || !isCsvFile.value) {
    convertStatus.value = '请先选择CSV文件';
    return;
  }

  isConverting.value = true;
  convertStatus.value = '正在转换...';

  try {
    const binBuffer = await csvFileToBin(selectedFile.value, tableName.value);
    convertedBinFile.value = binBuffer;
    convertStatus.value = `转换成功！文件大小: ${binBuffer.length} 字节`;
  } catch (error) {
    console.error('CSV转换失败:', error);
    convertStatus.value = `转换失败: ${error.message}`;
    convertedBinFile.value = null;
  } finally {
    isConverting.value = false;
  }
};

// 下载BIN文件
const downloadBinFile = () => {
  if (!convertedBinFile.value) {
    convertStatus.value = '没有可下载的文件';
    return;
  }

  try {
    // 创建Blob并下载
    const blob = new Blob([convertedBinFile.value], { type: 'application/octet-stream' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = `${tableName.value || 'ntc_table'}.bin`;
    document.body.appendChild(a);
    a.click();
    document.body.removeChild(a);
    URL.revokeObjectURL(url);
    convertStatus.value = 'BIN文件下载成功！';
  } catch (error) {
    console.error('下载失败:', error);
    convertStatus.value = `下载失败: ${error.message}`;
  }
};

const startTransfer = async () => {
  if (!selectedFile.value) {
    transferStatus.value = '请先选择文件';
    return;
  }

  if (!protocol.isAvailable || !electron.isElectron) {
    transferStatus.value = '设备未连接';
    return;
  }

  // Validate file ID and convert to protocol file type
  const fileTypeValue = parseInt(fileType.value); // '1' or '2' from UI
  const id = parseInt(fileId.value);
  
  // Map UI file type (1, 2) to protocol file type (0x01, 0x02)
  // Protocol file types start from 0x01 (NTC table) and 0x02 (firmware)
  let protocolFileType;
  if (fileTypeValue === 1) {
    protocolFileType = protocol.PROTOCOL.FILE_TYPE_NTC_TABLE; // 0x01
  } else if (fileTypeValue === 2) {
    protocolFileType = protocol.PROTOCOL.FILE_TYPE_FIRMWARE; // 0x02
  } else {
    transferStatus.value = '无效的文件类型';
    return;
  }
  
  if (protocolFileType === protocol.PROTOCOL.FILE_TYPE_NTC_TABLE && (id < 0 || id > 9)) {
    transferStatus.value = 'NTC 表文件 ID 必须在 0-9 范围内';
    return;
  }
  
  if (protocolFileType === protocol.PROTOCOL.FILE_TYPE_FIRMWARE && id !== 255) {
    transferStatus.value = '固件文件 ID 必须为 255';
    return;
  }

  isTransferring.value = true;
  transferProgress.value = 0;
  transferStatus.value = '准备传输...';

  try {
    let fileBuffer;
    
    // 如果选择了CSV文件，需要先转换为BIN格式
    if (isCsvFile.value) {
      // 如果还没有转换，自动进行转换
      if (!convertedBinFile.value) {
        transferStatus.value = '正在自动转换CSV为BIN格式...';
        try {
          const binBuffer = await csvFileToBin(selectedFile.value, tableName.value);
          convertedBinFile.value = binBuffer;
          transferStatus.value = '转换完成，开始传输...';
        } catch (error) {
          console.error('CSV自动转换失败:', error);
          transferStatus.value = `转换失败: ${error.message}`;
          transferProgress.value = 0;
          isTransferring.value = false;
          return;
        }
      }
      // 使用转换后的BIN文件
      fileBuffer = convertedBinFile.value;
      transferStatus.value = '使用转换后的BIN文件进行传输...';
    } else {
      // 对于BIN文件，直接读取原始文件
      fileBuffer = await readFileAsBuffer(selectedFile.value);
    }
    
    // Start file transfer
    const result = await protocol.transferFile(
      protocolFileType,
      id,
      fileBuffer,
      electron,
      (progress, status) => {
        transferProgress.value = progress;
        transferStatus.value = status;
      }
    );

    currentTransferCancel = result.cancelTransfer;
    
    if (result.success) {
      transferProgress.value = 100;
      transferStatus.value = '文件传输成功！';
      
      // 如果是NTC表文件，更新缓存并重新计算电压
      if (protocolFileType === protocol.PROTOCOL.FILE_TYPE_NTC_TABLE) {
        await updateNtcTableCache(id, fileBuffer);
      }
    }
  } catch (error) {
    console.error('文件传输失败:', error);
    transferStatus.value = `传输失败: ${error.message}`;
    transferProgress.value = 0;
  } finally {
    isTransferring.value = false;
    currentTransferCancel = null;
  }
};

const cancelTransfer = () => {
  if (currentTransferCancel) {
    currentTransferCancel();
  }
  isTransferring.value = false;
  transferProgress.value = 0;
  transferStatus.value = '传输已取消';
  currentTransferCancel = null;
};

// Helper function to read file as Buffer
function readFileAsBuffer(file) {
  return new Promise((resolve, reject) => {
    const reader = new FileReader();
    reader.onload = (e) => {
      try {
        // Convert ArrayBuffer to Node.js Buffer
        const arrayBuffer = e.target.result;
        const buffer = Buffer.from(arrayBuffer);
        resolve(buffer);
      } catch (error) {
        reject(new Error(`读取文件失败: ${error.message}`));
      }
    };
    reader.onerror = () => {
      reject(new Error('读取文件时发生错误'));
    };
    reader.readAsArrayBuffer(file);
  });
}

/**
 * 更新NTC表缓存并触发电压重新计算
 * @param {number} ntcTableId - NTC表ID (0-9)
 * @param {Buffer} ntcTableData - NTC表数据
 */
const updateNtcTableCache = async (ntcTableId, ntcTableData) => {
  try {
    console.log(`更新NTC表 ${ntcTableId} 的缓存...`);
    
    // 确保ntcTableCache存在
    if (!store.ntcTableCache) {
      store.ntcTableCache = {};
    }
    
    // 更新所有使用该NTC表的通道的缓存
    const maxChannels = store.channelCount > 0 ? store.channelCount : 8;
    let updatedChannels = [];
    
    for (let ch = 0; ch < maxChannels; ch++) {
      const channelData = store.channelData[ch];
      if (channelData && channelData.ntcIdx === ntcTableId) {
        const cacheKey = `${ch}_${ntcTableId}`;
        // 使用Vue的响应式更新方式
        store.ntcTableCache[cacheKey] = Buffer.from(ntcTableData); // 创建新的Buffer副本
        updatedChannels.push(ch);
        console.log(`通道 ${ch} 的NTC表 ${ntcTableId} 缓存已更新`);
      }
    }
    
    // 同时更新所有可能使用该表的通道（即使当前没有设置ntcIdx，也预先缓存）
    // 这样可以确保后续切换NTC表索引时能立即使用
    for (let ch = 0; ch < maxChannels; ch++) {
      const cacheKey = `${ch}_${ntcTableId}`;
      if (!store.ntcTableCache[cacheKey]) {
        store.ntcTableCache[cacheKey] = Buffer.from(ntcTableData);
      }
    }
    
    if (updatedChannels.length > 0) {
      console.log(`已更新 ${updatedChannels.length} 个通道的NTC表缓存: 通道 ${updatedChannels.join(', ')}`);
      transferStatus.value += ` 已更新 ${updatedChannels.length} 个通道的NTC表缓存`;
    } else {
      console.log(`NTC表 ${ntcTableId} 缓存已更新（当前没有通道使用，但已预缓存）`);
      transferStatus.value += ` NTC表缓存已更新`;
    }
    
    // 由于Vue 3的响应式系统，缓存更新后，ChannelCard的watch会自动触发重新计算
  } catch (error) {
    console.error(`更新NTC表缓存失败:`, error);
    transferStatus.value += ` (警告: 更新缓存失败)`;
  }
};
</script>


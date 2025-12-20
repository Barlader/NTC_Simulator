<template>
  <div class="h-full p-5">
    <div class="flex gap-2">
      <button @click="exportData" class="btn btn-success">
        导出 CSV
      </button>
      <button @click="exportParams" class="btn btn-info">
        导出参数
      </button>
    </div>
  </div>
</template>

<script setup>
import { useElectron } from '../composables/useElectron';

const electron = useElectron();

const exportData = async () => {
  // TODO: 实现数据导出逻辑
  console.log('导出数据');
};

const exportParams = async () => {
  // TODO: 实现参数导出逻辑
  console.log('导出参数');
};
</script>




<template>
  <div class="card h-full flex flex-col">
    <!-- 标签导航 -->
    <ul class="flex border-b border-gray-200 bg-gray-50 px-5">
      <li v-for="tab in tabs" :key="tab.id">
        <button
          @click="activeTab = tab.id"
          :class="[
            'px-6 py-4 font-medium transition-colors border-b-2',
            activeTab === tab.id
              ? 'text-blue-600 border-blue-600 bg-white'
              : 'text-gray-600 border-transparent hover:text-blue-600 hover:border-blue-300'
          ]"
        >
          {{ tab.label }}
        </button>
      </li>
    </ul>

    <!-- 标签内容 -->
    <div class="flex-1 overflow-hidden">
      <ChannelTable v-if="activeTab === 'channel'" />
      <ParameterSettings v-else-if="activeTab === 'params'" />
      <FileTransfer v-else-if="activeTab === 'file'" />
      <DataExport v-else-if="activeTab === 'export'" />
    </div>
  </div>
</template>

<script setup>
import { ref } from 'vue';
import ChannelTable from './ChannelTable.vue';
import ParameterSettings from './ParameterSettings.vue';
import FileTransfer from './FileTransfer.vue';
import DataExport from './DataExport.vue';

const activeTab = ref('channel');

const tabs = [
  { id: 'channel', label: '通道表格' },
  { id: 'params', label: '参数设置' },
  { id: 'file', label: '文件传输' },
  { id: 'export', label: '数据导出' },
];
</script>







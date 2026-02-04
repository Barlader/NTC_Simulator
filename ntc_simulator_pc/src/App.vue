<template>
  <div class="min-h-screen gradient-primary p-8">
    <div class="h-[calc(100vh-4rem)] flex flex-col gap-8">
      <div class="flex gap-8 flex-1 min-h-0">
        <!-- 左侧：设备连接面板 -->
        <DeviceConnection class="flex-shrink-0 w-[400px] min-w-[350px] max-w-[500px]" />
        
        <!-- 右侧：标签页视图 -->
        <div class="flex-1 min-w-[500px] min-h-0">
          <MainTabs />
        </div>
      </div>
    </div>
  </div>
</template>

<script setup>
import DeviceConnection from './components/DeviceConnection.vue';
import MainTabs from './components/MainTabs.vue';
</script>

<style scoped>
.gradient-primary {
  background: linear-gradient(135deg, #667eea 0%, #764ba2 100%);
}
</style>







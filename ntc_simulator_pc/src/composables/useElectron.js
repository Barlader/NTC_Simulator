// Electron IPC 通信封装
export function useElectron() {
  let ipcRenderer = null;
  
  // 尝试获取 Electron IPC
  try {
    if (typeof window !== 'undefined' && window.require) {
      ipcRenderer = window.require('electron').ipcRenderer;
    } else if (typeof require !== 'undefined') {
      ipcRenderer = require('electron').ipcRenderer;
    }
  } catch (error) {
    console.warn('Electron IPC not available:', error);
  }
  
  if (!ipcRenderer) {
    console.warn('Electron IPC not available - running in browser mode');
    return {
      isElectron: false,
      getPorts: async () => [],
      openPort: async () => { throw new Error('Not in Electron environment'); },
      closePort: async () => { throw new Error('Not in Electron environment'); },
      sendData: async () => { throw new Error('Not in Electron environment'); },
      saveCSV: async () => { throw new Error('Not in Electron environment'); },
      onSerialData: () => () => {},
      onSerialAscii: () => () => {},
      onSerialError: () => () => {},
      onSerialClosed: () => () => {},
    };
  }

  return {
    isElectron: true,
    getPorts: async () => {
      return await ipcRenderer.invoke('get-ports');
    },
    openPort: async (port, baudRate) => {
      return await ipcRenderer.invoke('open-port', { port, baudRate });
    },
    closePort: async () => {
      return await ipcRenderer.invoke('close-port');
    },
    sendData: async (data) => {
      // 如果 data 是 Buffer，需要转换为 Array 以便 IPC 传输
      let dataToSend = data;
      if (Buffer.isBuffer(data)) {
        dataToSend = Array.from(data);
      } else if (data instanceof Array) {
        dataToSend = data;
      } else {
        dataToSend = Array.from(Buffer.from(data));
      }
      
      const result = await ipcRenderer.invoke('send-data', dataToSend);
      if (!result.success) {
        throw new Error(result.error || 'Send data failed');
      }
      return result;
    },
    saveCSV: async (content, filename) => {
      return await ipcRenderer.invoke('save-csv', { content, filename });
    },
    saveBinary: async (buffer, filename) => {
      // Electron IPC supports Buffer objects directly and will serialize them
      // as {type: 'Buffer', data: [...]}. We can pass the Buffer directly.
      // However, to avoid potential issues with very large buffers, we'll
      // use the buffer's toJSON() method which is more reliable.
      let dataToSend;
      if (Buffer.isBuffer(buffer)) {
        // Use toJSON() which returns {type: 'Buffer', data: [...]}
        // This is the standard way Electron IPC handles Buffer objects
        dataToSend = buffer.toJSON();
      } else if (buffer instanceof Uint8Array) {
        // Convert Uint8Array to Buffer format
        dataToSend = Buffer.from(buffer).toJSON();
      } else {
        // Try to convert to Buffer first
        dataToSend = Buffer.from(buffer).toJSON();
      }
      return await ipcRenderer.invoke('save-binary', { data: dataToSend, filename });
    },
    onSerialData: (callback) => {
      ipcRenderer.on('serial-data', (event, frame) => callback(frame));
      return () => ipcRenderer.removeAllListeners('serial-data');
    },
    onSerialAscii: (callback) => {
      ipcRenderer.on('serial-ascii', (event, asciiString) => callback(asciiString));
      return () => ipcRenderer.removeAllListeners('serial-ascii');
    },
    onSerialError: (callback) => {
      ipcRenderer.on('serial-error', (event, error) => callback(error));
      return () => ipcRenderer.removeAllListeners('serial-error');
    },
    onSerialClosed: (callback) => {
      ipcRenderer.on('serial-closed', () => callback());
      return () => ipcRenderer.removeAllListeners('serial-closed');
    },
  };
}


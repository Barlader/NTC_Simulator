// 协议处理 composable
import { ref } from 'vue';

// 导入协议模块（需要将 protocol.js 转换为 ES 模块或使用动态导入）
let PROTOCOL, ProtocolHelper, buildFrame;

// 动态加载协议模块
function loadProtocol() {
  if (typeof window !== 'undefined' && window.require) {
    try {
      // 尝试使用相对路径（相对于项目根目录）
      const path = window.require('path');
      const protocolPath = path.join(process.cwd(), 'protocol');
      const protocol = window.require(protocolPath);
      PROTOCOL = protocol.PROTOCOL;
      ProtocolHelper = protocol.ProtocolHelper;
      buildFrame = protocol.buildFrame;
      console.log('Protocol module loaded successfully');
      return true;
    } catch (error) {
      console.error('Failed to load protocol module:', error);
      // 尝试直接加载
      try {
        const protocol = window.require('./protocol');
        PROTOCOL = protocol.PROTOCOL;
        ProtocolHelper = protocol.ProtocolHelper;
        buildFrame = protocol.buildFrame;
        console.log('Protocol module loaded with relative path');
        return true;
      } catch (e) {
        console.error('Failed to load protocol module with relative path:', e);
        return false;
      }
    }
  }
  return false;
}

export function useProtocol(store = null, logger = null) {
  const isProtocolLoaded = loadProtocol();
  
  if (!isProtocolLoaded) {
    console.warn('Protocol module not available');
    return {
      isAvailable: false,
      getParam: async () => {},
      setParam: async () => {},
      refreshAllParams: async () => {},
      handleSerialData: () => {},
      saveParams: async () => {},
      updateDacFromParam: async () => {},
    };
  }

  const channelData = ref({});
  const pendingRequests = new Map();
  const requestTimeout = 3000;
  const requestSequence = ref(0);
  const requestDelay = 50;

  // 初始化通道数据
  for (let ch = 0; ch < 8; ch++) {
    channelData.value[ch] = {
      temp: null,
      res: null,
      refVolt: null,
      ntcIdx: null
    };
  }

  // 日志函数
  // logDebug will check showDebug state from store before logging
  const logDebug = (message) => {
    // Check if debug logging is enabled in store
    if (store && store.showDebug && logger?.debug) {
      logger.debug(message);
    }
  };
  const logInfo = logger?.info || (() => {});
  const logError = logger?.error || (() => {});

  // 生成唯一请求ID
  function generateRequestId(cmd, data) {
    if (data && data.length > 0) {
      const dataHash = Array.from(data).slice(0, 4).reduce((sum, b, i) => sum + (b << (i * 8)), 0);
      return `${cmd}_${dataHash}_${requestSequence.value++}`;
    } else {
      return `${cmd}_${requestSequence.value++}`;
    }
  }

  // 发送命令并等待响应（带重试机制，所有命令默认使用）
  // timeout: 超时时间（毫秒，默认300ms）
  // maxRetries: 最大重试次数（默认3次）
  async function sendCommandWithRetry(cmd, data, timeout = 300, maxRetries = 3, electron) {
    let lastError = null;
    for (let attempt = 0; attempt <= maxRetries; attempt++) {
      try {
        if (attempt > 0) {
          logDebug(`重试发送命令: CMD=0x${cmd.toString(16).padStart(2, '0')}, 重试次数=${attempt}/${maxRetries}`);
          // 重试前稍作延迟
          await new Promise(resolve => setTimeout(resolve, 50));
        }
        return await sendCommand(cmd, data, timeout, electron);
      } catch (error) {
        lastError = error;
        if (attempt < maxRetries) {
          logDebug(`命令发送失败，准备重试: ${error.message}`);
          continue;
        } else {
          throw new Error(`命令发送失败，已重试${maxRetries}次: ${error.message}`);
        }
      }
    }
    throw lastError;
  }

  // 发送命令并等待响应
  async function sendCommand(cmd, data, timeout = requestTimeout, electron) {
    if (!electron || !electron.isElectron) {
      throw new Error('设备未连接');
    }

    const frame = buildFrame(cmd, data);
    const requestId = generateRequestId(cmd, data);
    const expectedResponseCmd = cmd | 0x80;

    return new Promise((resolve, reject) => {
      const timeoutId = setTimeout(() => {
        pendingRequests.delete(requestId);
        reject(new Error('请求超时'));
      }, timeout);

      // 保存参数类型用于匹配响应（仅对 GET_PARAM/SET_PARAM 有效）
      // 对于文件传输命令，不使用参数类型匹配
      const isParamCommand = (cmd === PROTOCOL.CMD_GET_PARAM || cmd === PROTOCOL.CMD_SET_PARAM);
      const paramType = (isParamCommand && data && data.length > 0) ? data[0] : null;
      pendingRequests.set(requestId, {
        resolve: (frame) => {
          clearTimeout(timeoutId);
          resolve(frame);
        },
        reject: (error) => {
          clearTimeout(timeoutId);
          reject(error);
        },
        expectedResponseCmd,
        paramType: paramType,
        timeoutId
      });
      
      // 根据命令类型显示不同的日志信息
      if (isParamCommand) {
      logDebug(`发送请求: CMD=0x${cmd.toString(16).padStart(2, '0')}, 参数类型=0x${paramType !== null ? paramType.toString(16).padStart(2, '0') : 'N/A'}, 请求ID=${requestId}, 预期响应CMD=0x${expectedResponseCmd.toString(16).padStart(2, '0')}, 待处理请求数=${pendingRequests.size}`);
      } else if (cmd === PROTOCOL.CMD_FILE_START) {
        const fileType = data && data.length > 0 ? data[0] : 'N/A';
        const fileId = data && data.length > 1 ? data[1] : 'N/A';
        const fileSize = data && data.length >= 6 ? data.readUInt32LE(2) : 'N/A';
        logDebug(`发送请求: CMD=0x${cmd.toString(16).padStart(2, '0')} (FILE_START), 文件类型=0x${fileType.toString(16).padStart(2, '0')}, 文件ID=0x${fileId.toString(16).padStart(2, '0')}, 文件大小=${fileSize}, 请求ID=${requestId}, 预期响应CMD=0x${expectedResponseCmd.toString(16).padStart(2, '0')}, 待处理请求数=${pendingRequests.size}`);
      } else if (cmd === PROTOCOL.CMD_FILE_DATA) {
        const offset = data && data.length >= 4 ? data.readUInt32LE(0) : 'N/A';
        const dataSize = data && data.length > 4 ? data.length - 4 : 0;
        logDebug(`发送请求: CMD=0x${cmd.toString(16).padStart(2, '0')} (FILE_DATA), 偏移=${offset}, 数据大小=${dataSize}, 请求ID=${requestId}, 预期响应CMD=0x${expectedResponseCmd.toString(16).padStart(2, '0')}, 待处理请求数=${pendingRequests.size}`);
      } else if (cmd === PROTOCOL.CMD_FILE_END) {
        const checksum = data && data.length > 0 ? data[0] : 'N/A';
        logDebug(`发送请求: CMD=0x${cmd.toString(16).padStart(2, '0')} (FILE_END), 校验和=0x${checksum.toString(16).padStart(2, '0')}, 请求ID=${requestId}, 预期响应CMD=0x${expectedResponseCmd.toString(16).padStart(2, '0')}, 待处理请求数=${pendingRequests.size}`);
      } else {
        logDebug(`发送请求: CMD=0x${cmd.toString(16).padStart(2, '0')}, 数据长度=${data ? data.length : 0}, 请求ID=${requestId}, 预期响应CMD=0x${expectedResponseCmd.toString(16).padStart(2, '0')}, 待处理请求数=${pendingRequests.size}`);
      }

      // 发送数据
      // frame 已经是 Buffer，直接发送
      electron.sendData(frame).catch(reject);
    });
  }

  // 处理串口数据
  function handleSerialData(frame, electron) {
    logDebug(`收到帧: CMD=0x${frame.cmd.toString(16).padStart(2, '0')}, LEN=${frame.dataLen}`);
    
    // 确保数据是 Buffer 格式
    let dataBuffer;
    if (Buffer.isBuffer(frame.data)) {
      dataBuffer = frame.data;
    } else if (Array.isArray(frame.data)) {
      dataBuffer = Buffer.from(frame.data);
    } else {
      dataBuffer = Buffer.from(frame.data);
    }

    const normalizedFrame = {
      cmd: frame.cmd,
      dataLen: frame.dataLen,
      data: dataBuffer,
      checksum: frame.checksum
    };

    // 对于 0x87 响应，显示详细数据
    if (frame.cmd === 0x87) {
      const dataHex = Array.from(dataBuffer).map(b => `0x${b.toString(16).padStart(2, '0')}`).join(' ');
      logDebug(`收到 GET_NTC_TABLE_START 响应: CMD=0x87, dataLen=${frame.dataLen}, data.length=${dataBuffer.length}, data=[${dataHex}]`);
      if (dataBuffer.length >= 6) {
        const status = dataBuffer[0];
        const fileId = dataBuffer[1];
        const fileSize = dataBuffer.readUInt32LE(2);
        logDebug(`解析: status=0x${status.toString(16).padStart(2, '0')}, fileId=${fileId}, fileSize=${fileSize} (0x${fileSize.toString(16)})`);
      }
    } else {
      logDebug(`收到响应: CMD=0x${frame.cmd.toString(16).padStart(2, '0')}, 数据长度=${frame.dataLen}`);
    }

    // 查找匹配的待处理请求
    let responseParamType = null;
    if ((frame.cmd === PROTOCOL.RESP_GET_PARAM || frame.cmd === PROTOCOL.RESP_SET_PARAM) && 
        dataBuffer.length >= 2) {
      responseParamType = dataBuffer[1]; // 参数类型在索引 1（status 在索引 0）
      logDebug(`响应参数类型: 0x${responseParamType.toString(16).padStart(2, '0')}`);
    }

    let matchedRequestId = null;
    for (const [requestId, requestInfo] of pendingRequests.entries()) {
      if (requestInfo.expectedResponseCmd === frame.cmd) {
        // 对于 GET_PARAM/SET_PARAM，优先通过参数类型匹配
        if (responseParamType !== null && requestInfo.paramType !== null) {
          if (requestInfo.paramType === responseParamType) {
            matchedRequestId = requestId;
            break;
          }
        } else {
          // 如果没有参数类型，使用 FIFO 方式匹配第一个请求
          matchedRequestId = requestId;
          break;
        }
      }
    }

    if (matchedRequestId) {
      const requestInfo = pendingRequests.get(matchedRequestId);
      pendingRequests.delete(matchedRequestId);
      logDebug(`找到匹配的待处理请求 (请求ID: ${matchedRequestId}${responseParamType !== null ? `, 参数类型=0x${responseParamType.toString(16).padStart(2, '0')}` : ''})`);
      if (requestInfo.resolve) {
        requestInfo.resolve(normalizedFrame);
      }
    } else {
      // 如果没有匹配到请求，记录详细信息以便调试
      logDebug(`未找到匹配的待处理请求 (响应CMD=0x${frame.cmd.toString(16).padStart(2, '0')}${responseParamType !== null ? `, 参数类型=0x${responseParamType.toString(16).padStart(2, '0')}` : ''})`);
      if (pendingRequests.size > 0) {
        const pendingDetails = Array.from(pendingRequests.entries()).map(([reqId, reqInfo]) => {
          return `请求ID=${reqId}, CMD=0x${(reqInfo.expectedResponseCmd & 0x7F).toString(16).padStart(2, '0')}, 参数类型=${reqInfo.paramType !== null ? '0x' + reqInfo.paramType.toString(16).padStart(2, '0') : 'N/A'}`;
        }).join('; ');
        logDebug(`待处理请求数=${pendingRequests.size}, 详情: [${pendingDetails || 'N/A'}]`);
      } else {
        logDebug(`没有待处理的请求`);
      }
    }

    // 处理响应（无论是否匹配到请求都要处理，以便更新数据）
    switch (frame.cmd) {
      case PROTOCOL.RESP_GET_PARAM:
        handleGetParamResponse(normalizedFrame);
        break;
      case PROTOCOL.RESP_SET_PARAM:
        handleSetParamResponse(normalizedFrame);
        break;
      case PROTOCOL.RESP_SET_DAC_RAW_VOLTAGE:
        handleSetDacResponse(normalizedFrame);
        break;
      case PROTOCOL.RESP_FILE_START:
      case PROTOCOL.RESP_FILE_DATA:
      case PROTOCOL.RESP_FILE_END:
        // File transfer responses are handled in transferFile function
        break;
      case PROTOCOL.RESP_GET_NTC_TABLE_START:
      case PROTOCOL.RESP_GET_NTC_TABLE_DATA:
      case PROTOCOL.RESP_GET_NTC_TABLE_END:
        // NTC table read responses are handled in readNtcTable function
        break;
      case PROTOCOL.RESP_SAVE_PARAM:
        handleSaveParamResponse(normalizedFrame);
        break;
    }
  }
  
  // 处理 SAVE_PARAM 响应
  function handleSaveParamResponse(frame) {
    const parsed = ProtocolHelper.parseSaveParamResponse(frame.data);
    if (!parsed) {
      logDebug(`解析 SAVE_PARAM 响应失败`);
      return;
    }
    
    if (parsed.status === PROTOCOL.STATUS_SUCCESS) {
      logInfo('参数保存成功');
    } else {
      const statusMessages = {
        [PROTOCOL.STATUS_WRITE_FAIL]: '写入失败',
        [PROTOCOL.STATUS_PARAM_ERROR]: '参数错误'
      };
      logError(`参数保存失败: ${statusMessages[parsed.status] || `状态码 0x${parsed.status.toString(16).padStart(2, '0')}`}`);
    }
  }

  // 处理 SET_DAC 响应
  function handleSetDacResponse(frame) {
    if (frame.data && frame.data.length > 0) {
      if (frame.data[0] === PROTOCOL.STATUS_SUCCESS) {
        logDebug('DAC 设置成功');
      } else {
        logError(`DAC 设置失败: 状态码 0x${frame.data[0].toString(16).padStart(2, '0')}`);
      }
    }
  }

  // 处理 GET_PARAM 响应
  function handleGetParamResponse(frame) {
    const parsed = ProtocolHelper.parseGetParamResponse(frame.data);
    if (!parsed) {
      logDebug(`解析 GET_PARAM 响应失败`);
      return;
    }

    let channel, type;
    const paramType = parsed.paramType;

    if (paramType >= PROTOCOL.PARAM_TYPE_CH0_TEMP && paramType <= PROTOCOL.PARAM_TYPE_CH7_TEMP) {
      channel = paramType - PROTOCOL.PARAM_TYPE_CH0_TEMP;
      type = 'temp';
    } else if (paramType >= PROTOCOL.PARAM_TYPE_CH0_RES && paramType <= PROTOCOL.PARAM_TYPE_CH7_RES) {
      channel = paramType - PROTOCOL.PARAM_TYPE_CH0_RES;
      type = 'res';
    } else if (paramType >= PROTOCOL.PARAM_TYPE_CH0_REF_VOLT && paramType <= PROTOCOL.PARAM_TYPE_CH7_REF_VOLT) {
      channel = paramType - PROTOCOL.PARAM_TYPE_CH0_REF_VOLT;
      type = 'refVolt'; // 使用驼峰命名以匹配 store
    } else if (paramType >= PROTOCOL.PARAM_TYPE_CH0_NTC_IDX && paramType <= PROTOCOL.PARAM_TYPE_CH7_NTC_IDX) {
      channel = paramType - PROTOCOL.PARAM_TYPE_CH0_NTC_IDX;
      type = 'ntcIdx'; // 使用驼峰命名以匹配 store
    } else {
      logDebug(`未知的参数类型: 0x${paramType.toString(16).padStart(2, '0')}`);
      return;
    }

    if (parsed.status === PROTOCOL.STATUS_SUCCESS) {
      if (!channelData.value[channel]) {
        channelData.value[channel] = {};
      }
      // 温度参数需要从0.1°C单位转换为°C单位（例如：500 -> 50.0）
      let displayValue = parsed.value;
      if (type === 'temp') {
        displayValue = parsed.value / 10.0;
      }
      channelData.value[channel][type] = displayValue;
      
      // 同步更新到全局 store
      if (store && store.channelData) {
        if (!store.channelData[channel]) {
          store.channelData[channel] = {};
        }
        store.channelData[channel][type] = displayValue;
      }
      
      logDebug(`更新通道 ${channel} 参数 ${type} = ${displayValue}${type === 'temp' ? '°C' : ''}`);
    } else {
      logError(`获取参数失败: 状态码 0x${parsed.status.toString(16).padStart(2, '0')}`);
    }
  }

  // 处理 SET_PARAM 响应
  function handleSetParamResponse(frame) {
    const parsed = ProtocolHelper.parseSetParamResponse(frame.data);
    if (!parsed) {
      logDebug(`解析 SET_PARAM 响应失败`);
      return;
    }
    
    if (parsed.status === PROTOCOL.STATUS_SUCCESS) {
      logDebug(`参数设置成功: 参数类型=0x${parsed.paramType.toString(16).padStart(2, '0')}`);
    } else {
      logError(`参数设置失败: 状态码 0x${parsed.status.toString(16).padStart(2, '0')}, 参数类型=0x${parsed.paramType.toString(16).padStart(2, '0')}`);
    }
  }

  // 获取参数
  async function getParam(channel, paramType, electron) {
    if (!electron || !electron.isElectron) {
      throw new Error('设备未连接');
    }

    let paramCode;
    switch (paramType) {
      case 'temp':
        paramCode = PROTOCOL.PARAM_TYPE_CH0_TEMP + channel;
        break;
      case 'res':
        paramCode = PROTOCOL.PARAM_TYPE_CH0_RES + channel;
        break;
      case 'ref_volt':
      case 'refVolt':
        paramCode = PROTOCOL.PARAM_TYPE_CH0_REF_VOLT + channel;
        break;
      case 'ntc_idx':
      case 'ntcIdx':
        paramCode = PROTOCOL.PARAM_TYPE_CH0_NTC_IDX + channel;
        break;
      default:
        throw new Error(`未知的参数类型: ${paramType}`);
    }

    const data = Buffer.from([paramCode]);
    await sendCommandWithRetry(PROTOCOL.CMD_GET_PARAM, data, 300, 3, electron);
    await new Promise(resolve => setTimeout(resolve, requestDelay));
  }

  // 设置参数
  async function setParam(channel, paramType, value, electron) {
    if (!electron || !electron.isElectron) {
      throw new Error('设备未连接');
    }

    let paramCode;
    let paramValue = value;
    switch (paramType) {
      case 'temp':
        paramCode = PROTOCOL.PARAM_TYPE_CH0_TEMP + channel;
        // 温度参数需要转换为0.1°C单位（例如：50°C -> 500）
        paramValue = Math.round(value * 10);
        break;
      case 'res':
        paramCode = PROTOCOL.PARAM_TYPE_CH0_RES + channel;
        break;
      case 'ref_volt':
      case 'refVolt':
        paramCode = PROTOCOL.PARAM_TYPE_CH0_REF_VOLT + channel;
        break;
      case 'ntc_idx':
      case 'ntcIdx':
        paramCode = PROTOCOL.PARAM_TYPE_CH0_NTC_IDX + channel;
        break;
      default:
        throw new Error(`未知的参数类型: ${paramType}`);
    }

    // 使用 Int32 格式写入值（与原代码保持一致）
    const data = Buffer.alloc(5);
    data[0] = paramCode;
    data.writeInt32LE(Math.round(paramValue), 1);

    await sendCommandWithRetry(PROTOCOL.CMD_SET_PARAM, data, 300, 3, electron);
    await new Promise(resolve => setTimeout(resolve, requestDelay));
  }

  // 刷新所有参数
  async function refreshAllParams(electron, onLog, channelCount = 8) {
    if (!electron || !electron.isElectron) {
      return;
    }

    if (onLog) onLog('刷新所有参数...');

    // 根据通道数刷新参数，默认8通道，兼容旧代码
    const maxChannels = channelCount > 0 ? channelCount : 8;
    for (let ch = 0; ch < maxChannels; ch++) {
      try {
        await getParam(ch, 'temp', electron);
        await getParam(ch, 'res', electron);
        await getParam(ch, 'ref_volt', electron);
        await getParam(ch, 'ntc_idx', electron);
      } catch (error) {
        if (onLog) onLog(`刷新通道 ${ch} 参数失败: ${error.message}`, 'error');
      }
    }

    if (onLog) onLog('参数刷新完成');
  }

  // 设置系统参数（背光、系统参考电压等）
  async function setSystemParam(paramType, value, electron) {
    if (!electron || !electron.isElectron) {
      throw new Error('设备未连接');
    }

    const data = Buffer.alloc(5);
    data[0] = paramType;
    data.writeInt32LE(Math.round(value), 1);

    await sendCommandWithRetry(PROTOCOL.CMD_SET_PARAM, data, 300, 3, electron);
    await new Promise(resolve => setTimeout(resolve, requestDelay));
  }

  // 保存参数到Flash存储
  async function saveParams(electron) {
    if (!electron || !electron.isElectron) {
      throw new Error('设备未连接');
    }

    // SAVE_PARAM命令不需要数据
    const data = Buffer.alloc(0);
    const response = await sendCommandWithRetry(PROTOCOL.CMD_SAVE_PARAM, data, 1000, 3, electron);
    
    // 解析响应
    const parsed = ProtocolHelper.parseSaveParamResponse(response.data);
    if (!parsed) {
      throw new Error('保存参数响应格式错误');
    }
    
    if (parsed.status !== PROTOCOL.STATUS_SUCCESS) {
      const statusMessages = {
        [PROTOCOL.STATUS_WRITE_FAIL]: '写入失败',
        [PROTOCOL.STATUS_PARAM_ERROR]: '参数错误'
      };
      throw new Error(statusMessages[parsed.status] || `保存失败: 状态码 0x${parsed.status.toString(16).padStart(2, '0')}`);
    }
    
    return true;
  }

  // 根据参数更新所有通道的DAC输出（总是更新所有4个通道）
  async function updateDacFromParam(electron) {
    if (!electron || !electron.isElectron) {
      throw new Error('设备未连接');
    }

    // UPDATE_DAC_FROM_PARAM命令不需要数据，总是更新所有4个通道
    const data = Buffer.alloc(0);

    const response = await sendCommandWithRetry(PROTOCOL.CMD_UPDATE_DAC_FROM_PARAM, data, 1000, 3, electron);
    
    // 解析响应
    const parsed = ProtocolHelper.parseUpdateDacFromParamResponse(response.data);
    if (!parsed) {
      throw new Error('更新DAC响应格式错误');
    }
    
    if (parsed.status !== PROTOCOL.STATUS_SUCCESS) {
      const statusMessages = {
        [PROTOCOL.STATUS_WRITE_FAIL]: '写入失败',
        [PROTOCOL.STATUS_PARAM_ERROR]: '参数错误'
      };
      throw new Error(statusMessages[parsed.status] || `更新DAC失败: 状态码 0x${parsed.status.toString(16).padStart(2, '0')}`);
    }
    
    return true;
  }

  // 设置DAC原始电压（所有4个通道）
  async function setDacRawVoltage(va, vb, vc, vd, electron) {
    if (!electron || !electron.isElectron) {
      throw new Error('设备未连接');
    }

    // 构建8字节数据: va(2) + vb(2) + vc(2) + vd(2)
    const data = Buffer.alloc(8);
    data.writeUInt16LE(va, 0);
    data.writeUInt16LE(vb, 2);
    data.writeUInt16LE(vc, 4);
    data.writeUInt16LE(vd, 6);

    await sendCommandWithRetry(PROTOCOL.CMD_SET_DAC_RAW_VOLTAGE, data, 300, 3, electron);
    await new Promise(resolve => setTimeout(resolve, requestDelay));
  }

  // Transfer file to device
  // fileType: PROTOCOL.FILE_TYPE_NTC_TABLE (0x01) or PROTOCOL.FILE_TYPE_FIRMWARE (0x02)
  // fileId: 0-9 for NTC table, 255 for firmware
  // fileData: Buffer containing file content
  // onProgress: callback function (progress: number, status: string) => void
  async function transferFile(fileType, fileId, fileData, electron, onProgress) {
    if (!electron || !electron.isElectron) {
      throw new Error('设备未连接');
    }

    if (!fileData || !Buffer.isBuffer(fileData)) {
      throw new Error('文件数据无效');
    }

    // Validate file type
    if (fileType !== PROTOCOL.FILE_TYPE_NTC_TABLE && fileType !== PROTOCOL.FILE_TYPE_FIRMWARE) {
      throw new Error(`无效的文件类型: 0x${fileType.toString(16).padStart(2, '0')}`);
    }

    const fileSize = fileData.length;
    const MAX_DATA_SIZE = 128; // Maximum data size per FILE_DATA command (per protocol spec)
    let offset = 0;
    let cancelled = false;

    // Set cancellation flag (used by cancelTransfer)
    const cancelTransfer = () => {
      cancelled = true;
    };

    try {
      // Step 1: Send FILE_START command
      if (onProgress) onProgress(0, '发送文件开始命令...');
      
      const startData = Buffer.alloc(6);
      startData[0] = fileType; // File type: 0x01 = NTC table, 0x02 = firmware
      startData[1] = fileId; // File ID: 0-9 for NTC, 255 for firmware
      startData.writeUInt32LE(fileSize, 2); // File size (4 bytes, little-endian)

      // FILE_START 可能需要初始化存储，使用1000ms超时，重试8次以提高可靠性
      const startResponse = await sendCommandWithRetry(PROTOCOL.CMD_FILE_START, startData, 1000, 8, electron);
      
      // Parse FILE_START response: [status(1), fileType(1), fileId(1)]
      if (startResponse.data.length < 3) {
        throw new Error('文件开始响应格式错误');
      }

      const startStatus = startResponse.data[0];
      if (startStatus !== PROTOCOL.STATUS_SUCCESS) {
        const statusMessages = {
          [PROTOCOL.STATUS_PARAM_ERROR]: '文件ID无效',
          [PROTOCOL.STATUS_WRITE_FAIL]: '存储空间不足',
          [PROTOCOL.STATUS_DEVICE_BUSY]: '设备忙，请稍后重试'
        };
        throw new Error(statusMessages[startStatus] || `文件开始失败: 状态码 0x${startStatus.toString(16).padStart(2, '0')}`);
      }

      if (onProgress) onProgress(5, '文件开始命令成功，开始传输数据...');

      // Step 2: Send file data in chunks
      while (offset < fileSize && !cancelled) {
        const remaining = fileSize - offset;
        const chunkSize = Math.min(remaining, MAX_DATA_SIZE);
        
        // Build FILE_DATA command: [offset(4), data(N)]
        const dataChunk = Buffer.alloc(4 + chunkSize);
        dataChunk.writeUInt32LE(offset, 0);
        fileData.copy(dataChunk, 4, offset, offset + chunkSize);

        if (onProgress) {
          const progress = Math.floor((offset / fileSize) * 90) + 5; // 5-95%
          onProgress(progress, `传输中: ${offset}/${fileSize} 字节 (${progress}%)`);
        }

        // FILE_DATA 命令需要更长的超时时间，因为设备需要同步写入flash（可能阻塞10-100ms）
        // 使用1000ms超时，重试8次以提高可靠性
        const dataResponse = await sendCommandWithRetry(PROTOCOL.CMD_FILE_DATA, dataChunk, 1000, 8, electron);
        
        // Parse FILE_DATA response: [status(1), offset(4)]
        if (dataResponse.data.length < 5) {
          throw new Error('文件数据响应格式错误');
        }

        const dataStatus = dataResponse.data[0];
        if (dataStatus !== PROTOCOL.STATUS_SUCCESS) {
          const statusMessages = {
            [PROTOCOL.STATUS_PARAM_ERROR]: '偏移地址错误',
            [PROTOCOL.STATUS_WRITE_FAIL]: '写入失败'
          };
          throw new Error(statusMessages[dataStatus] || `文件数据传输失败: 状态码 0x${dataStatus.toString(16).padStart(2, '0')}`);
        }

        const receivedOffset = dataResponse.data.readUInt32LE(1);
        if (receivedOffset !== offset) {
          throw new Error(`偏移地址不匹配: 期望 ${offset}, 收到 ${receivedOffset}`);
        }

        offset += chunkSize;
        
        // Small delay between chunks to avoid overwhelming the device
        await new Promise(resolve => setTimeout(resolve, 10));
      }

      if (cancelled) {
        if (onProgress) onProgress(0, '传输已取消');
        throw new Error('传输已取消');
      }

      // Step 3: Send FILE_END command
      if (onProgress) onProgress(95, '发送文件结束命令...');

      // Calculate simple checksum (sum of all bytes, modulo 256)
      let checksum = 0;
      for (let i = 0; i < fileData.length; i++) {
        checksum = (checksum + fileData[i]) & 0xFF;
      }

      const endData = Buffer.from([checksum]);
      // FILE_END 需要完成存储操作和校验，使用500ms超时，重试8次以提高可靠性
      const endResponse = await sendCommandWithRetry(PROTOCOL.CMD_FILE_END, endData, 500, 8, electron);
      
      // Parse FILE_END response: [status(1), reserved(1)]
      if (endResponse.data.length < 2) {
        throw new Error('文件结束响应格式错误');
      }

      const endStatus = endResponse.data[0];
      if (endStatus !== PROTOCOL.STATUS_SUCCESS) {
        const statusMessages = {
          [PROTOCOL.STATUS_PARAM_ERROR]: '参数错误',
          [PROTOCOL.STATUS_CHECKSUM_ERROR]: '校验失败',
          [PROTOCOL.STATUS_TRANSFER_INCOMPLETE]: '传输不完整'
        };
        throw new Error(statusMessages[endStatus] || `文件结束失败: 状态码 0x${endStatus.toString(16).padStart(2, '0')}`);
      }

      if (onProgress) onProgress(100, '文件传输完成');
      
      return {
        success: true,
        fileSize: fileSize,
        cancelTransfer: cancelTransfer
      };
    } catch (error) {
      if (onProgress) {
        onProgress(0, `传输失败: ${error.message}`);
      }
      throw error;
    }
  }

  // Read NTC table from device
  // fileId: 0-9 for NTC table
  // onProgress: callback function (progress: number, status: string) => void
  async function readNtcTable(fileId, electron, onProgress) {
    if (!electron || !electron.isElectron) {
      throw new Error('设备未连接');
    }

    if (fileId < 0 || fileId > 9) {
      throw new Error('NTC 表 ID 必须在 0-9 范围内');
    }

    const MAX_DATA_SIZE = 200; // Maximum data size per GET_NTC_TABLE_DATA command
    let offset = 0;
    let fileSize = 0;
    let fileData = null;
    let cancelled = false;

    // Set cancellation flag
    const cancelRead = () => {
      cancelled = true;
    };

    try {
      // Step 1: Send GET_NTC_TABLE_START command
      if (onProgress) onProgress(0, '发送读取开始命令...');
      
      const startData = Buffer.from([fileId]);
      logDebug(`发送 GET_NTC_TABLE_START 命令: fileId=${fileId}`);
      const startResponse = await sendCommandWithRetry(PROTOCOL.CMD_GET_NTC_TABLE_START, startData, 1000, 8, electron);
      
      logDebug(`收到 GET_NTC_TABLE_START 响应: CMD=0x${startResponse.cmd?.toString(16).padStart(2, '0') || 'N/A'}, dataLen=${startResponse.dataLen}, data.length=${startResponse.data?.length || 'N/A'}`);
      
      // Parse GET_NTC_TABLE_START response: [status(1), fileId(1), fileSize(4)]
      if (startResponse.data.length < 6) {
        logError(`响应数据长度不足: 期望>=6字节, 实际=${startResponse.data.length}字节`);
        throw new Error(`读取开始响应格式错误: 数据长度=${startResponse.data.length}, 期望>=6`);
      }

      const startStatus = startResponse.data[0];
      if (startStatus !== PROTOCOL.STATUS_SUCCESS) {
        const statusMessages = {
          [PROTOCOL.STATUS_PARAM_ERROR]: '参数错误',
          [PROTOCOL.STATUS_FILE_ID_INVALID]: '文件ID无效'
        };
        throw new Error(statusMessages[startStatus] || `读取开始失败: 状态码 0x${startStatus.toString(16).padStart(2, '0')}`);
      }

      const receivedFileId = startResponse.data[1];
      if (receivedFileId !== fileId) {
        throw new Error(`文件ID不匹配: 期望 ${fileId}, 收到 ${receivedFileId}`);
      }

      // 显示原始字节数据用于调试
      const rawBytes = [];
      for (let i = 0; i < Math.min(startResponse.data.length, 10); i++) {
        rawBytes.push(`0x${startResponse.data[i].toString(16).padStart(2, '0')}`);
      }
      logDebug(`响应原始数据 (前10字节): [${rawBytes.join(', ')}]`);
      
      // 读取文件大小（小端序，从索引2开始）
      const fileSizeBytes = startResponse.data.slice(2, 6);
      logDebug(`文件大小字节 (索引2-5): [${Array.from(fileSizeBytes).map(b => `0x${b.toString(16).padStart(2, '0')}`).join(', ')}]`);
      
      fileSize = startResponse.data.readUInt32LE(2);
      logDebug(`读取到的文件大小: ${fileSize} 字节 (0x${fileSize.toString(16).padStart(8, '0')})`);
      
      // 也尝试大端序读取，看看是否有字节序问题
      const fileSizeBE = startResponse.data.readUInt32BE(2);
      logDebug(`文件大小 (大端序): ${fileSizeBE} 字节 (0x${fileSizeBE.toString(16).padStart(8, '0')})`);
      
      if (fileSize === 0) {
        throw new Error('文件大小为0');
      }

      // 验证文件大小是否合理（最大 10MB，防止异常值导致内存分配失败）
      const MAX_FILE_SIZE = 10 * 1024 * 1024; // 10MB
      if (fileSize > MAX_FILE_SIZE) {
        logError(`文件大小异常: ${fileSize} 字节 (0x${fileSize.toString(16)}), 超过最大限制 ${MAX_FILE_SIZE} 字节`);
        logError(`原始字节: [${Array.from(fileSizeBytes).map(b => `0x${b.toString(16).padStart(2, '0')}`).join(', ')}]`);
        // 检查是否可能是字节序问题
        if (fileSizeBE > 0 && fileSizeBE < MAX_FILE_SIZE) {
          logError(`注意: 如果使用大端序读取，文件大小为 ${fileSizeBE} 字节，这在合理范围内`);
        }
        throw new Error(`文件大小异常: ${fileSize} 字节，超过最大限制 ${MAX_FILE_SIZE} 字节`);
      }
      
      // 检查响应数据本身的大小
      logDebug(`响应数据长度: ${startResponse.data.length} 字节`);

      // 尝试分配 Buffer，如果失败会抛出错误
      try {
        fileData = Buffer.alloc(fileSize);
      } catch (error) {
        if (error.message && error.message.includes('allocation')) {
          throw new Error(`无法分配内存: 文件大小 ${fileSize} 字节过大`);
        }
        throw error;
      }
      
      if (onProgress) onProgress(5, `文件大小: ${fileSize} 字节，开始读取数据...`);

      // Step 2: Read file data in chunks
      while (offset < fileSize && !cancelled) {
        const remaining = fileSize - offset;
        const chunkSize = Math.min(remaining, MAX_DATA_SIZE);
        
        // Build GET_NTC_TABLE_DATA command: [offset(4), length(1)]
        const dataRequest = Buffer.alloc(5);
        dataRequest.writeUInt32LE(offset, 0);
        dataRequest[4] = chunkSize;

        if (onProgress) {
          const progress = Math.floor((offset / fileSize) * 90) + 5; // 5-95%
          onProgress(progress, `读取中: ${offset}/${fileSize} 字节 (${progress}%)`);
        }

        // GET_NTC_TABLE_DATA command timeout
        const dataResponse = await sendCommandWithRetry(PROTOCOL.CMD_GET_NTC_TABLE_DATA, dataRequest, 1000, 8, electron);
        
        // Parse GET_NTC_TABLE_DATA response: [status(1), fileId(1), offset(4), dataLength(1), data(N)]
        if (dataResponse.data.length < 7) {
          throw new Error('读取数据响应格式错误');
        }

        const dataStatus = dataResponse.data[0];
        if (dataStatus !== PROTOCOL.STATUS_SUCCESS) {
          const statusMessages = {
            [PROTOCOL.STATUS_PARAM_ERROR]: '参数错误',
            [PROTOCOL.STATUS_OFFSET_ERROR]: '偏移地址错误',
            [PROTOCOL.STATUS_WRITE_FAIL]: '读取失败'
          };
          throw new Error(statusMessages[dataStatus] || `读取数据失败: 状态码 0x${dataStatus.toString(16).padStart(2, '0')}`);
        }

        const receivedFileId = dataResponse.data[1];
        const receivedOffset = dataResponse.data.readUInt32LE(2);
        const receivedDataLength = dataResponse.data[6];
        const receivedData = dataResponse.data.slice(7, 7 + receivedDataLength);

        if (receivedFileId !== fileId) {
          throw new Error(`文件ID不匹配: 期望 ${fileId}, 收到 ${receivedFileId}`);
        }

        if (receivedOffset !== offset) {
          throw new Error(`偏移地址不匹配: 期望 ${offset}, 收到 ${receivedOffset}`);
        }

        if (receivedDataLength !== chunkSize && offset + receivedDataLength !== fileSize) {
          throw new Error(`数据长度不匹配: 期望 ${chunkSize}, 收到 ${receivedDataLength}`);
        }

        // Copy received data to file buffer
        receivedData.copy(fileData, offset, 0, receivedDataLength);

        offset += receivedDataLength;
        
        // Small delay between chunks
        await new Promise(resolve => setTimeout(resolve, 10));
      }

      if (cancelled) {
        if (onProgress) onProgress(0, '读取已取消');
        throw new Error('读取已取消');
      }

      // Step 3: Send GET_NTC_TABLE_END command
      if (onProgress) onProgress(95, '发送读取结束命令...');

      const endData = Buffer.alloc(0);
      const endResponse = await sendCommandWithRetry(PROTOCOL.CMD_GET_NTC_TABLE_END, endData, 500, 8, electron);
      
      // Parse GET_NTC_TABLE_END response: [status(1), fileId(1)]
      if (endResponse.data.length < 2) {
        throw new Error('读取结束响应格式错误');
      }

      const endStatus = endResponse.data[0];
      if (endStatus !== PROTOCOL.STATUS_SUCCESS) {
        const statusMessages = {
          [PROTOCOL.STATUS_PARAM_ERROR]: '参数错误'
        };
        throw new Error(statusMessages[endStatus] || `读取结束失败: 状态码 0x${endStatus.toString(16).padStart(2, '0')}`);
      }

      if (onProgress) onProgress(100, 'NTC表读取完成');
      
      return {
        success: true,
        fileId: fileId,
        fileSize: fileSize,
        fileData: fileData,
        cancelRead: cancelRead
      };
    } catch (error) {
      if (onProgress) {
        onProgress(0, `读取失败: ${error.message}`);
      }
      throw error;
    }
  }

  // 获取PROTOCOL常量（从已加载的模块）
  const getProtocol = () => {
    if (PROTOCOL) {
      return PROTOCOL;
    }
    // 尝试从window获取
    if (typeof window !== 'undefined' && window.require) {
      try {
        const protocolModule = window.require('./protocol');
        return protocolModule.PROTOCOL;
      } catch (e) {
        console.error('无法加载协议模块:', e);
      }
    }
    return null;
  };

  // 获取ProtocolHelper（从已加载的模块）
  const getProtocolHelper = () => {
    if (ProtocolHelper) {
      return ProtocolHelper;
    }
    // 尝试从window获取
    if (typeof window !== 'undefined' && window.require) {
      try {
        const protocolModule = window.require('./protocol');
        return protocolModule.ProtocolHelper;
      } catch (e) {
        console.error('无法加载协议模块:', e);
      }
    }
    return null;
  };

  return {
    isAvailable: true,
    channelData,
    getParam,
    setParam,
    refreshAllParams,
    handleSerialData,
    sendCommand,
    setSystemParam,
    setDacRawVoltage,
    transferFile,
    readNtcTable,
    saveParams,
    updateDacFromParam,
    get PROTOCOL() { return getProtocol(); }, // 暴露PROTOCOL常量以便组件使用
    get ProtocolHelper() { return getProtocolHelper(); }, // 暴露ProtocolHelper以便组件使用
  };
}


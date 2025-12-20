const { ipcRenderer } = require('electron');
const { PROTOCOL, ProtocolHelper, buildFrame } = require('./protocol');

// Global state
const state = {
    isConnected: false,
    currentPort: null,
    currentBaudRate: 115200,
    channelData: {},
    pendingRequests: new Map(),
    requestTimeout: 3000,
    requestSequence: 0, // Sequence number for unique request ID
    requestDelay: 50, // Delay between requests in milliseconds (reduced from 100ms)
    autoRefreshInterval: null, // Auto refresh interval ID
    autoRefreshEnabled: false,
    autoRefreshDelay: 5000 // Auto refresh delay in milliseconds (5 seconds)
};

// UI elements
const elements = {
    deviceStatus: document.getElementById('device-status'),
    devicePort: document.getElementById('device-port'),
    deviceBaudrate: document.getElementById('device-baudrate'),
    deviceConnect: document.getElementById('device-connect'),
    controlPanel: document.getElementById('control-panel'),
    channelControls: document.getElementById('channel-controls'),
    dataTable: document.getElementById('data-table'),
    debugOutput: document.getElementById('debug-output'),
    autoScroll: document.getElementById('auto-scroll'),
    clearDebug: document.getElementById('clear-debug'),
    fileTransferPanel: document.getElementById('file-transfer-panel'),
    exportData: document.getElementById('export-data'),
    exportParams: document.getElementById('export-params')
};

// Request counter for timeout tracking
let requestCounter = 0;

/**
 * Initialize UI
 */
function initUI() {
    // Initialize channel controls
    initChannelControls();
    
    // Initialize data table
    initDataTable();
    
    // Load serial ports
    loadSerialPorts();
    
    // Set up event listeners
    setupEventListeners();
}

/**
 * Initialize channel controls (8 channels)
 */
function initChannelControls() {
    const channelsHtml = [];
    for (let ch = 0; ch < 8; ch++) {
        channelsHtml.push(`
            <div class="channel-card">
                <div class="channel-header">
                    <span>通道 ${ch}</span>
                    <select class="channel-config-select" id="ch${ch}-config" onchange="applyChannelConfig(${ch}, this.value)">
                        <option value="">自定义配置</option>
                        <option value="temp-25">25°C 标准温度</option>
                        <option value="temp-0">0°C 低温</option>
                        <option value="temp-50">50°C 中温</option>
                        <option value="temp-100">100°C 高温</option>
                        <option value="res-10k">10kΩ 标准电阻</option>
                        <option value="res-100k">100kΩ 高阻值</option>
                        <option value="ntc-table0">NTC 表 0</option>
                        <option value="ntc-table1">NTC 表 1</option>
                        <option value="ntc-table2">NTC 表 2</option>
                    </select>
                </div>
                <div class="channel-body">
                <div class="row">
                    <div class="col-md-4 param-group">
                        <label class="form-label">温度 (°C)</label>
                        <div class="input-group">
                            <input type="number" class="form-control" id="ch${ch}-temp" step="0.1">
                            <button class="btn btn-sm btn-primary" onclick="setParam(${ch}, 'temp')">设置</button>
                        </div>
                    </div>
                    <div class="col-md-4 param-group">
                        <label class="form-label">电阻 (Ω)</label>
                        <div class="input-group">
                            <input type="number" class="form-control" id="ch${ch}-res" step="0.1">
                            <button class="btn btn-sm btn-primary" onclick="setParam(${ch}, 'res')">设置</button>
                        </div>
                    </div>
                    <div class="col-md-4 param-group">
                        <label class="form-label">参考电压 (mV)</label>
                        <div class="input-group">
                            <input type="number" class="form-control" id="ch${ch}-ref-volt" step="0.1">
                            <button class="btn btn-sm btn-primary" onclick="setParam(${ch}, 'ref_volt')">设置</button>
                        </div>
                    </div>
                </div>
                <div class="row">
                    <div class="col-md-6 param-group">
                        <label class="form-label">NTC 表索引</label>
                        <div class="input-group">
                            <input type="number" class="form-control" id="ch${ch}-ntc-idx" min="0" max="9">
                            <button class="btn btn-sm btn-primary" onclick="setParam(${ch}, 'ntc_idx')">设置</button>
                        </div>
                    </div>
                    <div class="col-md-6 param-group">
                        <button class="btn btn-sm btn-info mt-4" onclick="getParam(${ch}, 'temp')">获取温度</button>
                        <button class="btn btn-sm btn-info mt-4" onclick="getParam(${ch}, 'res')">获取电阻</button>
                        </div>
                    </div>
                    </div>
                </div>
            </div>
        `);
    }
    elements.channelControls.innerHTML = channelsHtml.join('');
}

/**
 * Apply channel configuration preset
 */
function applyChannelConfig(channel, configType) {
    if (!configType) return;
    
    const configs = {
        'temp-25': { temp: 25, refVolt: 3300 },
        'temp-0': { temp: 0, refVolt: 3300 },
        'temp-50': { temp: 50, refVolt: 3300 },
        'temp-100': { temp: 100, refVolt: 3300 },
        'res-10k': { res: 10000, refVolt: 3300 },
        'res-100k': { res: 100000, refVolt: 3300 },
        'ntc-table0': { ntcIdx: 0 },
        'ntc-table1': { ntcIdx: 1 },
        'ntc-table2': { ntcIdx: 2 }
    };
    
    const config = configs[configType];
    if (!config) return;
    
    // Update input fields
    if (config.temp !== undefined) {
        const tempInput = document.getElementById(`ch${channel}-temp`);
        if (tempInput) {
            tempInput.value = config.temp;
            setParam(channel, 'temp');
        }
    }
    
    if (config.res !== undefined) {
        const resInput = document.getElementById(`ch${channel}-res`);
        if (resInput) {
            resInput.value = config.res;
            setParam(channel, 'res');
        }
    }
    
    if (config.refVolt !== undefined) {
        const refVoltInput = document.getElementById(`ch${channel}-ref-volt`);
        if (refVoltInput) {
            refVoltInput.value = config.refVolt;
            setParam(channel, 'ref_volt');
        }
    }
    
    if (config.ntcIdx !== undefined) {
        const ntcIdxInput = document.getElementById(`ch${channel}-ntc-idx`);
        if (ntcIdxInput) {
            ntcIdxInput.value = config.ntcIdx;
            setParam(channel, 'ntc_idx');
        }
    }
}

/**
 * Initialize data table
 */
function initDataTable() {
    const rowsHtml = [];
    for (let ch = 0; ch < 8; ch++) {
        rowsHtml.push(`
            <tr id="data-row-${ch}">
                <td>CH${ch}</td>
                <td id="data-temp-${ch}">-</td>
                <td id="data-res-${ch}">-</td>
                <td id="data-ref-volt-${ch}">-</td>
                <td id="data-ntc-idx-${ch}">-</td>
            </tr>
        `);
    }
    elements.dataTable.innerHTML = rowsHtml.join('');
    
    // Initialize channel data
    for (let ch = 0; ch < 8; ch++) {
        state.channelData[ch] = {
            temp: null,
            res: null,
            refVolt: null,
            ntcIdx: null
        };
    }
}

/**
 * Load available serial ports
 */
async function loadSerialPorts() {
    try {
        const ports = await ipcRenderer.invoke('get-ports');
        elements.devicePort.innerHTML = '<option value="">选择串口</option>';
        ports.forEach(port => {
            const option = document.createElement('option');
            option.value = port.path;
            option.textContent = `${port.path} - ${port.manufacturer || 'Unknown'}`;
            elements.devicePort.appendChild(option);
        });
    } catch (error) {
        logError('加载串口列表失败: ' + error.message);
    }
}

/**
 * Setup event listeners
 */
function setupEventListeners() {
    // Connection button
    elements.deviceConnect.addEventListener('click', async () => {
        if (state.isConnected) {
            await disconnect();
        } else {
            await connect();
        }
    });

    // Clear debug button
    elements.clearDebug.addEventListener('click', () => {
        elements.debugOutput.value = '';
    });

    // Export data button
    elements.exportData.addEventListener('click', exportDataToCSV);
    
    // Export params button
    elements.exportParams.addEventListener('click', exportParamsToCSV);

    // Serial data handler
    ipcRenderer.on('serial-data', (event, frame) => {
        handleSerialData(frame);
    });

    // Serial error handler
    ipcRenderer.on('serial-error', (event, message) => {
        logError('串口错误: ' + message);
    });

    // Serial closed handler
    ipcRenderer.on('serial-closed', () => {
        updateConnectionStatus(false);
        logInfo('串口已关闭');
    });

    // Refresh ports on port select focus
    elements.devicePort.addEventListener('focus', loadSerialPorts);
}

/**
 * Connect to serial port
 */
async function connect() {
    const port = elements.devicePort.value;
    const baudRate = parseInt(elements.deviceBaudrate.value);

    if (!port) {
        alert('请选择串口');
        return;
    }

    try {
        logInfo(`正在连接串口 ${port} (波特率: ${baudRate})...`);
        await ipcRenderer.invoke('open-port', { port, baudRate });
        state.isConnected = true;
        state.currentPort = port;
        state.currentBaudRate = baudRate;
        updateConnectionStatus(true);
        logInfo('串口连接成功');
        
        // Refresh all parameters after connection
        setTimeout(() => {
            refreshAllParams();
        }, 500);
    } catch (error) {
        logError('连接失败: ' + error.message);
        alert('连接失败: ' + error.message);
    }
}

/**
 * Disconnect from serial port
 */
async function disconnect() {
    try {
        // Stop auto refresh when disconnecting
        stopAutoRefresh();
        await ipcRenderer.invoke('close-port');
        state.isConnected = false;
        state.currentPort = null;
        updateConnectionStatus(false);
        logInfo('串口已断开');
    } catch (error) {
        logError('断开连接失败: ' + error.message);
    }
}

/**
 * Update connection status UI
 */
function updateConnectionStatus(connected) {
    state.isConnected = connected;
    if (connected) {
        elements.deviceStatus.classList.remove('status-disconnected');
        elements.deviceStatus.classList.add('status-connected');
        elements.deviceConnect.textContent = '断开';
        elements.devicePort.disabled = true;
        elements.deviceBaudrate.disabled = true;
        elements.controlPanel.style.display = 'block';
        // Hide placeholder and show control panel
        const placeholder = document.getElementById('control-panel-placeholder');
        if (placeholder) {
            placeholder.style.display = 'none';
        }
        // Show file transfer tab
        const fileTab = document.getElementById('file-tab');
        const filePane = document.getElementById('file-pane');
        if (fileTab) {
            fileTab.style.display = 'block';
        }
        if (filePane) {
            filePane.style.display = 'block';
        }
    } else {
        elements.deviceStatus.classList.remove('status-connected');
        elements.deviceStatus.classList.add('status-disconnected');
        elements.deviceConnect.textContent = '连接';
        elements.devicePort.disabled = false;
        elements.deviceBaudrate.disabled = false;
        elements.controlPanel.style.display = 'none';
        // Show placeholder
        const placeholder = document.getElementById('control-panel-placeholder');
        if (placeholder) {
            placeholder.style.display = 'block';
        }
        // Hide file transfer tab
        const fileTab = document.getElementById('file-tab');
        const filePane = document.getElementById('file-pane');
        if (fileTab) {
            fileTab.style.display = 'none';
            // Switch to params tab if currently on file tab
            const activeTab = document.querySelector('.nav-link.active');
            if (activeTab && activeTab.id === 'file-tab') {
                const paramsTab = document.getElementById('params-tab');
                if (paramsTab) {
                    paramsTab.click();
                }
            }
        }
        if (filePane) {
            filePane.style.display = 'none';
        }
    }
}

/**
 * Handle serial data (protocol frames)
 */
function handleSerialData(frame) {
    logDebug(`收到帧: CMD=0x${frame.cmd.toString(16).padStart(2, '0')}, LEN=${frame.dataLen}`);
    
    // Convert data to Buffer if it's not already (IPC serialization converts Buffer to Array)
    let dataBuffer;
    if (Buffer.isBuffer(frame.data)) {
        dataBuffer = frame.data;
    } else if (Array.isArray(frame.data)) {
        dataBuffer = Buffer.from(frame.data);
    } else if (frame.data instanceof Uint8Array) {
        dataBuffer = Buffer.from(frame.data);
    } else {
        dataBuffer = Buffer.from(frame.data);
    }
    
    // Create normalized frame with Buffer data
    const normalizedFrame = {
        cmd: frame.cmd,
        dataLen: frame.dataLen,
        data: dataBuffer,
        checksum: frame.checksum
    };
    
    // Find matching pending request by response command and data
    logDebug(`收到响应: CMD=0x${frame.cmd.toString(16).padStart(2, '0')}, 数据长度=${frame.dataLen}`);
    
    // Extract parameter type from response for GET_PARAM/SET_PARAM
    let responseParamType = null;
    if ((frame.cmd === PROTOCOL.RESP_GET_PARAM || frame.cmd === PROTOCOL.RESP_SET_PARAM) && 
        dataBuffer.length >= 2) {
        responseParamType = dataBuffer[1]; // Parameter type is at index 1 (after status)
    }
    
    // Find matching pending request
    let matchedRequestId = null;
    for (const [requestId, requestInfo] of state.pendingRequests.entries()) {
        if (requestInfo.expectedResponseCmd === frame.cmd) {
            // For GET_PARAM/SET_PARAM, match by parameter type for precision
            if (responseParamType !== null && requestInfo.paramType !== null) {
                if (requestInfo.paramType === responseParamType) {
                    matchedRequestId = requestId;
                    break;
                }
            } else {
                // For other commands or if param type matching fails, use FIFO
                matchedRequestId = requestId;
                break;
            }
        }
    }
    
    if (matchedRequestId) {
        const { resolve, timeoutId } = state.pendingRequests.get(matchedRequestId);
        clearTimeout(timeoutId);
        state.pendingRequests.delete(matchedRequestId);
        logDebug(`找到匹配的待处理请求 (请求ID: ${matchedRequestId}${responseParamType !== null ? `, 参数类型=0x${responseParamType.toString(16).padStart(2, '0')}` : ''})`);
        
        if (resolve) {
            resolve(normalizedFrame);
        }
    } else {
        logDebug(`未找到匹配的待处理请求 (响应CMD=0x${frame.cmd.toString(16).padStart(2, '0')}${responseParamType !== null ? `, 参数类型=0x${responseParamType.toString(16).padStart(2, '0')}` : ''})`);
    }
    
    // Handle different response types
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
            handleFileTransferResponse(normalizedFrame);
            break;
        default:
            logDebug(`未处理的响应: CMD=0x${frame.cmd.toString(16).padStart(2, '0')}`);
            break;
    }
}

/**
 * Generate unique request ID based on command and data
 * This ensures that requests with different data get different IDs
 */
function generateRequestId(cmd, data) {
    // Use command + first data byte (parameter type) + sequence number for uniqueness
    // For GET_PARAM and SET_PARAM, use parameter type from data[0]
    // For other commands, use sequence number
    if (data && data.length > 0) {
        const dataHash = Array.from(data).slice(0, 4).reduce((sum, b, i) => sum + (b << (i * 8)), 0);
        return `${cmd}_${dataHash}_${state.requestSequence++}`;
    } else {
        return `${cmd}_${state.requestSequence++}`;
    }
}

/**
 * Send command and wait for response
 */
async function sendCommand(cmd, data, timeout = state.requestTimeout) {
    if (!state.isConnected) {
        throw new Error('设备未连接');
    }

    const frame = buildFrame(cmd, data);
    // Generate unique request ID based on command and data
    const requestId = generateRequestId(cmd, data);
    const expectedResponseCmd = cmd | 0x80; // Expected response command
    
    logDebug(`发送命令: CMD=0x${cmd.toString(16).padStart(2, '0')}, 数据长度=${data.length}, 请求ID=${requestId}`);
    
    return new Promise((resolve, reject) => {
        // Set up timeout
        const timeoutId = setTimeout(() => {
            state.pendingRequests.delete(requestId);
            logError(`命令 0x${cmd.toString(16).padStart(2, '0')} 请求超时 (请求ID: ${requestId})`);
            reject(new Error('请求超时'));
        }, timeout);

        // Store request with expected response command for matching
        // For GET_PARAM/SET_PARAM, store parameter type for precise matching
        let paramType = null;
        if ((cmd === PROTOCOL.CMD_GET_PARAM || cmd === PROTOCOL.CMD_SET_PARAM) && data && data.length > 0) {
            paramType = data[0];
        }
        
        state.pendingRequests.set(requestId, { 
            resolve, 
            timeoutId, 
            cmd: cmd,
            expectedResponseCmd: expectedResponseCmd,
            data: Buffer.from(data), // Store a copy for matching
            paramType: paramType // Store parameter type for GET_PARAM/SET_PARAM matching
        });

        // Send frame
        ipcRenderer.invoke('send-data', frame).then(result => {
            if (!result.success) {
                clearTimeout(timeoutId);
                state.pendingRequests.delete(requestId);
                reject(new Error(result.error || '发送失败'));
            } else {
                logDebug(`命令 0x${cmd.toString(16).padStart(2, '0')} 发送成功，等待响应... (请求ID: ${requestId})`);
            }
        }).catch(error => {
            clearTimeout(timeoutId);
            state.pendingRequests.delete(requestId);
            reject(error);
        });
    });
}

/**
 * Set parameter
 */
async function setParam(channel, paramType) {
    if (!state.isConnected) {
        alert('设备未连接');
        return;
    }

    try {
        let paramCode, value;
        
        // Get parameter code and value based on type
        switch (paramType) {
            case 'temp':
                paramCode = PROTOCOL.PARAM_TYPE_CH0_TEMP + channel;
                value = parseFloat(document.getElementById(`ch${channel}-temp`).value);
                break;
            case 'res':
                paramCode = PROTOCOL.PARAM_TYPE_CH0_RES + channel;
                value = parseFloat(document.getElementById(`ch${channel}-res`).value);
                break;
            case 'ref_volt':
                paramCode = PROTOCOL.PARAM_TYPE_CH0_REF_VOLT + channel;
                value = parseFloat(document.getElementById(`ch${channel}-ref-volt`).value);
                break;
            case 'ntc_idx':
                paramCode = PROTOCOL.PARAM_TYPE_CH0_NTC_IDX + channel;
                value = parseInt(document.getElementById(`ch${channel}-ntc-idx`).value);
                break;
            default:
                alert('无效的参数类型');
                return;
        }

        if (isNaN(value)) {
            alert('请输入有效的数值');
            return;
        }

        const data = Buffer.alloc(5);
        data[0] = paramCode;
        data.writeInt32LE(value, 1);
        
        logInfo(`设置通道 ${channel} 参数 ${paramType}: ${value}`);
        const response = await sendCommand(PROTOCOL.CMD_SET_PARAM, data);
        
        if (response.data[0] === PROTOCOL.STATUS_SUCCESS) {
            logInfo(`设置成功: 通道 ${channel}, ${paramType} = ${value}`);
        } else {
            logError(`设置失败: 状态码 0x${response.data[0].toString(16)}`);
        }
    } catch (error) {
        logError(`设置参数失败: ${error.message}`);
    }
}

/**
 * Get parameter
 */
async function getParam(channel, paramType) {
    if (!state.isConnected) {
        alert('设备未连接');
        return;
    }

    try {
        let paramCode;
        
        switch (paramType) {
            case 'temp':
                paramCode = PROTOCOL.PARAM_TYPE_CH0_TEMP + channel;
                break;
            case 'res':
                paramCode = PROTOCOL.PARAM_TYPE_CH0_RES + channel;
                break;
            case 'ref_volt':
                paramCode = PROTOCOL.PARAM_TYPE_CH0_REF_VOLT + channel;
                break;
            case 'ntc_idx':
                paramCode = PROTOCOL.PARAM_TYPE_CH0_NTC_IDX + channel;
                break;
            default:
                alert('无效的参数类型');
                return;
        }

        const response = await sendCommand(PROTOCOL.CMD_GET_PARAM, Buffer.from([paramCode]));
        
        if (response.data[0] === PROTOCOL.STATUS_SUCCESS) {
            const parsed = ProtocolHelper.parseGetParamResponse(response.data);
            if (parsed) {
                updateChannelData(channel, paramType, parsed.value);
                logInfo(`获取成功: 通道 ${channel}, ${paramType} = ${parsed.value}`);
            }
        } else {
            logError(`获取失败: 状态码 0x${response.data[0].toString(16)}`);
        }
    } catch (error) {
        logError(`获取参数失败: ${error.message}`);
    }
}

/**
 * Handle GET_PARAM response
 */
function handleGetParamResponse(frame) {
    const parsed = ProtocolHelper.parseGetParamResponse(frame.data);
    if (!parsed) return;

    const paramType = parsed.paramType;
    let channel, type;
    
    if (paramType >= PROTOCOL.PARAM_TYPE_CH0_TEMP && paramType <= PROTOCOL.PARAM_TYPE_CH7_TEMP) {
        channel = paramType - PROTOCOL.PARAM_TYPE_CH0_TEMP;
        type = 'temp';
    } else if (paramType >= PROTOCOL.PARAM_TYPE_CH0_RES && paramType <= PROTOCOL.PARAM_TYPE_CH7_RES) {
        channel = paramType - PROTOCOL.PARAM_TYPE_CH0_RES;
        type = 'res';
    } else if (paramType >= PROTOCOL.PARAM_TYPE_CH0_REF_VOLT && paramType <= PROTOCOL.PARAM_TYPE_CH7_REF_VOLT) {
        channel = paramType - PROTOCOL.PARAM_TYPE_CH0_REF_VOLT;
        type = 'ref_volt';
    } else if (paramType >= PROTOCOL.PARAM_TYPE_CH0_NTC_IDX && paramType <= PROTOCOL.PARAM_TYPE_CH7_NTC_IDX) {
        channel = paramType - PROTOCOL.PARAM_TYPE_CH0_NTC_IDX;
        type = 'ntc_idx';
    } else {
        return;
    }

    if (parsed.status === PROTOCOL.STATUS_SUCCESS) {
        updateChannelData(channel, type, parsed.value);
    }
}

/**
 * Handle SET_PARAM response
 */
function handleSetParamResponse(frame) {
    const parsed = ProtocolHelper.parseSetParamResponse(frame.data);
    if (parsed && parsed.status === PROTOCOL.STATUS_SUCCESS) {
        logInfo('参数设置成功');
    } else {
        logError(`参数设置失败: 状态码 0x${(parsed ? parsed.status : 0xFF).toString(16)}`);
    }
}

/**
 * Handle SET_DAC response
 */
function handleSetDacResponse(frame) {
    if (frame.data[0] === PROTOCOL.STATUS_SUCCESS) {
        logInfo('DAC 设置成功');
    } else {
        logError(`DAC 设置失败: 状态码 0x${frame.data[0].toString(16)}`);
    }
}

/**
 * Update channel data and UI
 */
function updateChannelData(channel, type, value) {
    if (channel < 0 || channel > 7) return;

    // Update state
    if (!state.channelData[channel]) {
        state.channelData[channel] = {};
    }
    state.channelData[channel][type] = value;

    // Update UI input
    const inputId = `ch${channel}-${type === 'ref_volt' ? 'ref-volt' : type === 'ntc_idx' ? 'ntc-idx' : type}`;
    const input = document.getElementById(inputId);
    if (input) {
        input.value = value;
    }

    // Update data table
    const cellId = `data-${type === 'ref_volt' ? 'ref-volt' : type === 'ntc_idx' ? 'ntc-idx' : type}-${channel}`;
    const cell = document.getElementById(cellId);
    if (cell) {
        cell.textContent = value !== null ? value : '-';
    }
}

/**
 * Refresh all parameters
 * Add delay between requests to avoid conflicts
 */
async function refreshAllParams() {
    if (!state.isConnected) return;

    logInfo('刷新所有参数...');
    
    // Process requests sequentially to avoid conflicts
    // Wait for each request to complete before sending the next one
    for (let ch = 0; ch < 8; ch++) {
        try {
            await getParam(ch, 'temp');
            await new Promise(resolve => setTimeout(resolve, state.requestDelay));
            
            await getParam(ch, 'res');
            await new Promise(resolve => setTimeout(resolve, state.requestDelay));
            
            await getParam(ch, 'ref_volt');
            await new Promise(resolve => setTimeout(resolve, state.requestDelay));
            
            await getParam(ch, 'ntc_idx');
            await new Promise(resolve => setTimeout(resolve, state.requestDelay));
        } catch (error) {
            logError(`刷新通道 ${ch} 参数失败: ${error.message}`);
            // Continue with next channel even if one fails
        }
    }
    
    logInfo('参数刷新完成');
}

/**
 * Start auto refresh
 */
function startAutoRefresh() {
    if (!state.isConnected || state.autoRefreshEnabled) {
        return;
    }
    
    state.autoRefreshEnabled = true;
    logInfo(`启动自动刷新 (间隔: ${state.autoRefreshDelay / 1000}秒)`);
    
    // Refresh immediately
    refreshAllParams();
    
    // Set up interval
    state.autoRefreshInterval = setInterval(() => {
        if (state.isConnected && state.autoRefreshEnabled) {
            refreshAllParams();
        } else {
            stopAutoRefresh();
        }
    }, state.autoRefreshDelay);
}

/**
 * Stop auto refresh
 */
function stopAutoRefresh() {
    if (state.autoRefreshInterval) {
        clearInterval(state.autoRefreshInterval);
        state.autoRefreshInterval = null;
    }
    state.autoRefreshEnabled = false;
    logInfo('停止自动刷新');
}

/**
 * Toggle auto refresh
 */
function toggleAutoRefresh() {
    if (state.autoRefreshEnabled) {
        stopAutoRefresh();
        // Update both buttons
        const btn1 = document.getElementById('toggle-auto-refresh');
        const btn2 = document.getElementById('toggle-auto-refresh-params');
        if (btn1) {
            btn1.textContent = '开启自动刷新';
            btn1.classList.remove('btn-danger');
            btn1.classList.add('btn-success');
        }
        if (btn2) {
            btn2.textContent = '开启自动刷新';
            btn2.classList.remove('btn-danger');
            btn2.classList.add('btn-success');
        }
    } else {
        startAutoRefresh();
        // Update both buttons
        const btn1 = document.getElementById('toggle-auto-refresh');
        const btn2 = document.getElementById('toggle-auto-refresh-params');
        if (btn1) {
            btn1.textContent = '停止自动刷新';
            btn1.classList.remove('btn-success');
            btn1.classList.add('btn-danger');
        }
        if (btn2) {
            btn2.textContent = '停止自动刷新';
            btn2.classList.remove('btn-success');
            btn2.classList.add('btn-danger');
        }
    }
}

/**
 * Set DAC raw voltage (all 4 channels)
 * Protocol: 8 bytes = va(2) + vb(2) + vc(2) + vd(2)
 */
async function setDacRawVoltage() {
    if (!state.isConnected) {
        alert('设备未连接');
        return;
    }

    try {
        const va = parseInt(document.getElementById('dac-va').value) || 0;
        const vb = parseInt(document.getElementById('dac-vb').value) || 0;
        const vc = parseInt(document.getElementById('dac-vc').value) || 0;
        const vd = parseInt(document.getElementById('dac-vd').value) || 0;

        // Validate values
        if (isNaN(va) || va < 0 || va > 65535 ||
            isNaN(vb) || vb < 0 || vb > 65535 ||
            isNaN(vc) || vc < 0 || vc > 65535 ||
            isNaN(vd) || vd < 0 || vd > 65535) {
            alert('电压值必须在 0-65535 之间');
            return;
        }

        // Build 8-byte data: va(2) + vb(2) + vc(2) + vd(2)
        const data = Buffer.alloc(8);
        data.writeUInt16LE(va, 0);
        data.writeUInt16LE(vb, 2);
        data.writeUInt16LE(vc, 4);
        data.writeUInt16LE(vd, 6);

        // Debug: log data bytes
        logDebug(`DAC 数据: [${Array.from(data).map(b => '0x' + b.toString(16).padStart(2, '0')).join(', ')}]`);
        logInfo(`设置 DAC: A=${va}, B=${vb}, C=${vc}, D=${vd}`);
        const response = await sendCommand(PROTOCOL.CMD_SET_DAC_RAW_VOLTAGE, data);

        if (response.data[0] === PROTOCOL.STATUS_SUCCESS) {
            logInfo(`DAC 设置成功: A=${va}, B=${vb}, C=${vc}, D=${vd}`);
        } else {
            logError(`DAC 设置失败: 状态码 0x${response.data[0].toString(16)}`);
        }
    } catch (error) {
        logError(`设置 DAC 失败: ${error.message}`);
    }
}

/**
 * Clear all DAC channels (set to 0)
 */
function clearAllDac() {
    document.getElementById('dac-va').value = 0;
    document.getElementById('dac-vb').value = 0;
    document.getElementById('dac-vc').value = 0;
    document.getElementById('dac-vd').value = 0;
}

/**
 * Set backlight
 */
async function setBacklight() {
    if (!state.isConnected) {
        alert('设备未连接');
        return;
    }

    try {
        const value = parseInt(document.getElementById('backlight').value);
        if (isNaN(value) || value < 0 || value > 100) {
            alert('背光值必须在 0-100 之间');
            return;
        }

        const data = Buffer.alloc(5);
        data[0] = PROTOCOL.PARAM_TYPE_BACKLIGHT;
        data.writeInt32LE(value, 1);
        const response = await sendCommand(PROTOCOL.CMD_SET_PARAM, data);

        if (response.data[0] === PROTOCOL.STATUS_SUCCESS) {
            logInfo(`背光设置成功: ${value}`);
        } else {
            logError(`背光设置失败: 状态码 0x${response.data[0].toString(16)}`);
        }
    } catch (error) {
        logError(`设置背光失败: ${error.message}`);
    }
}

/**
 * Set system reference voltage
 */
async function setSysRefVolt() {
    if (!state.isConnected) {
        alert('设备未连接');
        return;
    }

    try {
        const value = parseFloat(document.getElementById('sys-ref-volt').value);
        if (isNaN(value) || value < 0 || value > 5000) {
            alert('参考电压值必须在 0-5000 mV 之间');
            return;
        }

        const data = Buffer.alloc(5);
        data[0] = PROTOCOL.PARAM_TYPE_SYS_REF_VOLT;
        data.writeInt32LE(Math.round(value), 1);
        const response = await sendCommand(PROTOCOL.CMD_SET_PARAM, data);

        if (response.data[0] === PROTOCOL.STATUS_SUCCESS) {
            logInfo(`系统参考电压设置成功: ${value} mV`);
        } else {
            logError(`系统参考电压设置失败: 状态码 0x${response.data[0].toString(16)}`);
        }
    } catch (error) {
        logError(`设置系统参考电压失败: ${error.message}`);
    }
}

/**
 * Export data to CSV
 */
async function exportDataToCSV() {
    const timestamp = new Date().toISOString().replace(/[:.]/g, '-');
    const filename = `ntc_data_${timestamp}.csv`;
    
    let csv = '时间戳,通道,温度(°C),电阻(Ω),参考电压(mV),NTC表索引\n';
    
    for (let ch = 0; ch < 8; ch++) {
        const data = state.channelData[ch];
        csv += `${new Date().toISOString()},CH${ch},${data.temp || '-'},${data.res || '-'},${data.refVolt || '-'},${data.ntcIdx || '-'}\n`;
    }

    try {
        await ipcRenderer.invoke('save-csv', { content: csv, filename });
        logInfo(`数据已导出到: ${filename}`);
        alert(`数据已导出到: data/${filename}`);
    } catch (error) {
        logError(`导出数据失败: ${error.message}`);
        alert(`导出失败: ${error.message}`);
    }
}

/**
 * Export parameters to CSV
 */
async function exportParamsToCSV() {
    const timestamp = new Date().toISOString().replace(/[:.]/g, '-');
    const filename = `ntc_params_${timestamp}.csv`;
    
    let csv = '参数类型,通道,值\n';
    
    for (let ch = 0; ch < 8; ch++) {
        const data = state.channelData[ch];
        if (data.temp !== null) csv += `温度,CH${ch},${data.temp}\n`;
        if (data.res !== null) csv += `电阻,CH${ch},${data.res}\n`;
        if (data.refVolt !== null) csv += `参考电压,CH${ch},${data.refVolt}\n`;
        if (data.ntcIdx !== null) csv += `NTC表索引,CH${ch},${data.ntcIdx}\n`;
    }

    try {
        await ipcRenderer.invoke('save-csv', { content: csv, filename });
        logInfo(`参数已导出到: ${filename}`);
        alert(`参数已导出到: data/${filename}`);
    } catch (error) {
        logError(`导出参数失败: ${error.message}`);
        alert(`导出失败: ${error.message}`);
    }
}

/**
 * Handle file transfer response
 */
function handleFileTransferResponse(frame) {
    logDebug(`文件传输响应: CMD=0x${frame.cmd.toString(16).padStart(2, '0')}`);
    // TODO: Implement file transfer handling
}

/**
 * Log functions
 */
function logInfo(message) {
    log('INFO', message);
}

function logError(message) {
    log('ERROR', message);
}

function logDebug(message) {
    log('DEBUG', message);
}

function log(level, message) {
    const timestamp = new Date().toLocaleTimeString();
    const logMessage = `[${timestamp}] [${level}] ${message}\n`;
    elements.debugOutput.value += logMessage;
    
    if (elements.autoScroll.checked) {
        elements.debugOutput.scrollTop = elements.debugOutput.scrollHeight;
    }
}

// Make functions available globally for onclick handlers
window.setParam = setParam;
window.getParam = getParam;
window.setDacRawVoltage = setDacRawVoltage;
window.clearAllDac = clearAllDac;
window.setBacklight = setBacklight;
window.setSysRefVolt = setSysRefVolt;
window.refreshAllParams = refreshAllParams;
window.toggleAutoRefresh = toggleAutoRefresh;
window.applyChannelConfig = applyChannelConfig;

// Initialize when DOM is ready
if (document.readyState === 'loading') {
    document.addEventListener('DOMContentLoaded', initUI);
} else {
    initUI();
}


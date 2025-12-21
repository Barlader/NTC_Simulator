/**
 * @file protocol.js
 * @brief UART protocol implementation for NTC Simulator
 * 
 * Protocol format: [Frame Header(2)] [Command(1)] [Data Length(1)] [Data(0-255)] [Checksum(1)]
 */

// Protocol constants
const PROTOCOL = {
    // Frame header
    FRAME_HEADER_1: 0xAA,
    FRAME_HEADER_2: 0x55,
    MAX_DATA_LEN: 255,
    
    // Request commands
    CMD_SET_PARAM: 0x01,
    CMD_GET_PARAM: 0x02,
    CMD_FILE_START: 0x03,
    CMD_FILE_DATA: 0x04,
    CMD_FILE_END: 0x05,
    CMD_SET_DAC_RAW_VOLTAGE: 0x06,
    CMD_GET_NTC_TABLE_START: 0x07,
    CMD_GET_NTC_TABLE_DATA: 0x08,
    CMD_GET_NTC_TABLE_END: 0x09,
    CMD_SAVE_PARAM: 0x0A,
    CMD_UPDATE_DAC_FROM_PARAM: 0x0B,
    
    // Response commands
    RESP_SET_PARAM: 0x81,
    RESP_GET_PARAM: 0x82,
    RESP_FILE_START: 0x83,
    RESP_FILE_DATA: 0x84,
    RESP_FILE_END: 0x85,
    RESP_SET_DAC_RAW_VOLTAGE: 0x86,
    RESP_GET_NTC_TABLE_START: 0x87,
    RESP_GET_NTC_TABLE_DATA: 0x88,
    RESP_GET_NTC_TABLE_END: 0x89,
    RESP_SAVE_PARAM: 0x8A,
    RESP_UPDATE_DAC_FROM_PARAM: 0x8B,
    
    // Parameter types - Temperature (0x00-0x07)
    PARAM_TYPE_CH0_TEMP: 0x00,
    PARAM_TYPE_CH1_TEMP: 0x01,
    PARAM_TYPE_CH2_TEMP: 0x02,
    PARAM_TYPE_CH3_TEMP: 0x03,
    PARAM_TYPE_CH4_TEMP: 0x04,
    PARAM_TYPE_CH5_TEMP: 0x05,
    PARAM_TYPE_CH6_TEMP: 0x06,
    PARAM_TYPE_CH7_TEMP: 0x07,
    
    // Parameter types - Resistance (0x08-0x0F)
    PARAM_TYPE_CH0_RES: 0x08,
    PARAM_TYPE_CH1_RES: 0x09,
    PARAM_TYPE_CH2_RES: 0x0A,
    PARAM_TYPE_CH3_RES: 0x0B,
    PARAM_TYPE_CH4_RES: 0x0C,
    PARAM_TYPE_CH5_RES: 0x0D,
    PARAM_TYPE_CH6_RES: 0x0E,
    PARAM_TYPE_CH7_RES: 0x0F,
    
    // Parameter types - Reference voltage (0x10-0x17)
    PARAM_TYPE_CH0_REF_VOLT: 0x10,
    PARAM_TYPE_CH1_REF_VOLT: 0x11,
    PARAM_TYPE_CH2_REF_VOLT: 0x12,
    PARAM_TYPE_CH3_REF_VOLT: 0x13,
    PARAM_TYPE_CH4_REF_VOLT: 0x14,
    PARAM_TYPE_CH5_REF_VOLT: 0x15,
    PARAM_TYPE_CH6_REF_VOLT: 0x16,
    PARAM_TYPE_CH7_REF_VOLT: 0x17,
    
    // Other parameters
    PARAM_TYPE_BACKLIGHT: 0x18,
    PARAM_TYPE_SYS_REF_VOLT: 0x19,
    
    // NTC table index (0x1A-0x21)
    PARAM_TYPE_CH0_NTC_IDX: 0x1A,
    PARAM_TYPE_CH1_NTC_IDX: 0x1B,
    PARAM_TYPE_CH2_NTC_IDX: 0x1C,
    PARAM_TYPE_CH3_NTC_IDX: 0x1D,
    PARAM_TYPE_CH4_NTC_IDX: 0x1E,
    PARAM_TYPE_CH5_NTC_IDX: 0x1F,
    PARAM_TYPE_CH6_NTC_IDX: 0x20,
    PARAM_TYPE_CH7_NTC_IDX: 0x21,
    // Device information
    PARAM_TYPE_SN_CODE: 0x22,
    
    // File types
    FILE_TYPE_NTC_TABLE: 0x01,
    FILE_TYPE_FIRMWARE: 0x02,
    
    // Status codes
    STATUS_SUCCESS: 0x00,
    STATUS_PARAM_ERROR: 0x01,          // 通用参数错误
    STATUS_WRITE_FAIL: 0x02,            // 写入失败
    STATUS_CHECKSUM_ERROR: 0x03,        // 校验和错误
    STATUS_FRAME_ERROR: 0x04,           // 帧格式错误
    STATUS_CMD_UNSUPPORTED: 0x05,       // 不支持的命令
    STATUS_DEVICE_BUSY: 0x06,           // 设备忙
    STATUS_TRANSFER_INCOMPLETE: 0x07,   // 传输不完整
    // 以下状态码在实际使用中映射到 STATUS_PARAM_ERROR (0x01)
    // 它们用于提供更具体的错误信息，但状态码值相同
    STATUS_OFFSET_ERROR: 0x01,          // 偏移地址错误（映射到 PARAM_ERROR）
    STATUS_FILE_ID_INVALID: 0x01,       // 文件ID无效（映射到 PARAM_ERROR）
    STATUS_STORAGE_FULL: 0x02,          // 存储空间已满（映射到 WRITE_FAIL）
    STATUS_CHECKSUM_FAIL: 0x01,         // 校验失败（映射到 PARAM_ERROR）
    STATUS_CHANNEL_INVALID: 0x01,       // 通道无效（映射到 PARAM_ERROR）
    STATUS_OUT_OF_RANGE: 0x02,          // 超出范围（映射到 WRITE_FAIL）
    
    // Channel definitions
    CHANNEL_MIN: 0,
    CHANNEL_MAX: 7,
    CHANNEL_SYSTEM: 0xFF,
    
    // Timeouts (milliseconds)
    RX_TIMEOUT_MS: 1000,
    TX_TIMEOUT_MS: 3000
};

// Frame reception state machine
const FRAME_STATE = {
    WAIT_HEADER_1: 0,
    WAIT_HEADER_2: 1,
    WAIT_CMD: 2,
    WAIT_LEN: 3,
    RECEIVE_DATA: 4,
    WAIT_CHECKSUM: 5,
    CHECK_CHECKSUM: 6,
    COMPLETE: 7
};

/**
 * Calculate checksum (sum of all bytes, modulo 256)
 * @param {Buffer} data - Data buffer
 * @returns {number} Checksum value (0-255)
 */
function calculateChecksum(data) {
    let checksum = 0;
    for (let i = 0; i < data.length; i++) {
        checksum = (checksum + data[i]) & 0xFF;
    }
    return checksum;
}

/**
 * Build protocol frame
 * @param {number} cmd - Command code
 * @param {Buffer} data - Data buffer (optional)
 * @returns {Buffer} Complete frame buffer
 */
function buildFrame(cmd, data = Buffer.alloc(0)) {
    if (data.length > PROTOCOL.MAX_DATA_LEN) {
        throw new Error('Data length exceeds maximum');
    }
    
    const dataLen = data.length;
    const checksumBuffer = Buffer.from([cmd, dataLen, ...data]);
    const checksum = calculateChecksum(checksumBuffer);
    
    const frame = Buffer.alloc(2 + 1 + 1 + dataLen + 1);
    frame[0] = PROTOCOL.FRAME_HEADER_1;
    frame[1] = PROTOCOL.FRAME_HEADER_2;
    frame[2] = cmd;
    frame[3] = dataLen;
    data.copy(frame, 4, 0, dataLen);
    frame[4 + dataLen] = checksum;
    
    return frame;
}

/**
 * Protocol frame parser
 */
class ProtocolParser {
    constructor() {
        this.state = FRAME_STATE.WAIT_HEADER_1;
        this.frame = {
            cmd: 0,
            dataLen: 0,
            data: Buffer.alloc(0),
            checksum: 0
        };
        this.rxCount = 0;
        this.onFrameReceived = null;
        this.onAsciiChar = null; // Callback for ASCII characters
        this.asciiBuffer = Buffer.alloc(0); // Buffer for accumulating ASCII characters
        this.asciiTimeout = null; // Timeout for flushing ASCII buffer
    }
    
    /**
     * Process received byte
     * @param {number} byte - Received byte (0-255)
     */
    processByte(byte) {
        switch (this.state) {
            case FRAME_STATE.WAIT_HEADER_1:
                if (byte === PROTOCOL.FRAME_HEADER_1) {
                    // Flush any accumulated ASCII characters before starting frame
                    this.flushAsciiBuffer();
                    this.state = FRAME_STATE.WAIT_HEADER_2;
                } else {
                    // Not a frame header, might be ASCII character
                    // Check if byte is printable ASCII (0x20-0x7E) or common control chars (0x09, 0x0A, 0x0D)
                    if ((byte >= 0x20 && byte <= 0x7E) || byte === 0x09 || byte === 0x0A || byte === 0x0D) {
                        this.appendAsciiChar(byte);
                    }
                    // If byte is 0xAA but not followed by 0x55, it might be part of ASCII
                    // We'll handle this in the next byte processing
                }
                break;
                
            case FRAME_STATE.WAIT_HEADER_2:
                if (byte === PROTOCOL.FRAME_HEADER_2) {
                    this.state = FRAME_STATE.WAIT_CMD;
                } else {
                    // Not a valid frame header, reset and check if this byte is ASCII or another header
                    this.reset();
                    if (byte === PROTOCOL.FRAME_HEADER_1) {
                        this.state = FRAME_STATE.WAIT_HEADER_2;
                    } else {
                        // Check if byte is printable ASCII (0x20-0x7E) or common control chars (0x09, 0x0A, 0x0D)
                        if ((byte >= 0x20 && byte <= 0x7E) || byte === 0x09 || byte === 0x0A || byte === 0x0D) {
                            this.appendAsciiChar(byte);
                        }
                    }
                }
                break;
                
            case FRAME_STATE.WAIT_CMD:
                this.frame.cmd = byte;
                this.state = FRAME_STATE.WAIT_LEN;
                break;
                
            case FRAME_STATE.WAIT_LEN:
                this.frame.dataLen = byte;
                // Strict check: dataLen must be <= MAX_DATA_LEN
                if (this.frame.dataLen > PROTOCOL.MAX_DATA_LEN) {
                    console.error(`[ProtocolParser] Invalid dataLen: ${this.frame.dataLen}, max: ${PROTOCOL.MAX_DATA_LEN}, resetting parser`);
                    this.reset();
                    return;
                }
                if (this.frame.dataLen === 0) {
                    this.state = FRAME_STATE.WAIT_CHECKSUM;
                } else {
                    // Additional safety check before allocating buffer
                    if (this.frame.dataLen > PROTOCOL.MAX_DATA_LEN) {
                        console.error(`[ProtocolParser] DataLen exceeds max before allocation: ${this.frame.dataLen}`);
                        this.reset();
                        return;
                    }
                    try {
                        this.frame.data = Buffer.alloc(this.frame.dataLen);
                        this.rxCount = 0;
                        this.state = FRAME_STATE.RECEIVE_DATA;
                    } catch (error) {
                        console.error(`[ProtocolParser] Failed to allocate buffer for dataLen=${this.frame.dataLen}:`, error);
                        this.reset();
                        return;
                    }
                }
                break;
                
            case FRAME_STATE.RECEIVE_DATA:
                this.frame.data[this.rxCount] = byte;
                this.rxCount++;
                if (this.rxCount >= this.frame.dataLen) {
                    this.state = FRAME_STATE.WAIT_CHECKSUM;
                }
                break;
                
            case FRAME_STATE.WAIT_CHECKSUM:
                this.frame.checksum = byte;
                this.state = FRAME_STATE.CHECK_CHECKSUM;
                this.checkChecksum();
                break;
                
            default:
                this.reset();
                break;
        }
    }
    
    /**
     * Check frame checksum
     */
    checkChecksum() {
        try {
            // Safety check: ensure dataLen is reasonable
            if (this.frame.dataLen > PROTOCOL.MAX_DATA_LEN) {
                console.error(`[ProtocolParser] Invalid dataLen in checkChecksum: ${this.frame.dataLen}, max: ${PROTOCOL.MAX_DATA_LEN}`);
                this.reset();
                return;
            }
            
            // Build checksum buffer safely
            let checksumBuffer;
            if (this.frame.dataLen === 0) {
                checksumBuffer = Buffer.from([this.frame.cmd, this.frame.dataLen]);
            } else {
                // For small buffers, use spread operator
                // For larger buffers, use Buffer.concat to avoid memory issues
                if (this.frame.dataLen <= 100) {
                    checksumBuffer = Buffer.from([
                        this.frame.cmd,
                        this.frame.dataLen,
                        ...this.frame.data
                    ]);
                } else {
                    // Use Buffer.concat for larger buffers
                    checksumBuffer = Buffer.concat([
                        Buffer.from([this.frame.cmd, this.frame.dataLen]),
                        this.frame.data
                    ]);
                }
            }
            
            const calculatedChecksum = calculateChecksum(checksumBuffer);
            
            if (calculatedChecksum === this.frame.checksum) {
                this.state = FRAME_STATE.COMPLETE;
                if (this.onFrameReceived) {
                    // Create a copy of the data buffer
                    const dataCopy = Buffer.from(this.frame.data);
                    this.onFrameReceived({
                        cmd: this.frame.cmd,
                        dataLen: this.frame.dataLen,
                        data: dataCopy,
                        checksum: this.frame.checksum
                    });
                }
            } else {
                // Checksum error
                console.error(`[ProtocolParser] Checksum error: calculated=0x${calculatedChecksum.toString(16).padStart(2, '0')}, received=0x${this.frame.checksum.toString(16).padStart(2, '0')}, CMD=0x${this.frame.cmd.toString(16).padStart(2, '0')}, dataLen=${this.frame.dataLen}`);
            }
        } catch (error) {
            console.error(`[ProtocolParser] Error in checkChecksum:`, error);
        }
        this.reset();
    }
    
    /**
     * Append ASCII character to buffer
     * @param {number} byte - ASCII byte
     */
    appendAsciiChar(byte) {
        this.asciiBuffer = Buffer.concat([this.asciiBuffer, Buffer.from([byte])]);
        
        // Clear existing timeout
        if (this.asciiTimeout) {
            clearTimeout(this.asciiTimeout);
        }
        
        // Set timeout to flush buffer after 50ms of silence
        this.asciiTimeout = setTimeout(() => {
            this.flushAsciiBuffer();
        }, 50);
        
        // If buffer gets too large, flush immediately (max 256 bytes)
        if (this.asciiBuffer.length >= 256) {
            this.flushAsciiBuffer();
        }
    }
    
    /**
     * Flush ASCII buffer and send to callback
     */
    flushAsciiBuffer() {
        if (this.asciiBuffer.length > 0 && this.onAsciiChar) {
            const asciiString = this.asciiBuffer.toString('utf8');
            this.onAsciiChar(asciiString);
            this.asciiBuffer = Buffer.alloc(0);
        }
        if (this.asciiTimeout) {
            clearTimeout(this.asciiTimeout);
            this.asciiTimeout = null;
        }
    }
    
    /**
     * Reset parser state
     */
    reset() {
        this.state = FRAME_STATE.WAIT_HEADER_1;
        this.frame = {
            cmd: 0,
            dataLen: 0,
            data: Buffer.alloc(0),
            checksum: 0
        };
        this.rxCount = 0;
    }
    
    /**
     * Cleanup resources
     */
    destroy() {
        this.flushAsciiBuffer();
        if (this.asciiTimeout) {
            clearTimeout(this.asciiTimeout);
            this.asciiTimeout = null;
        }
    }
}

/**
 * Protocol helper functions
 */
class ProtocolHelper {
    /**
     * Build SET_PARAM command frame
     * @param {number} paramType - Parameter type
     * @param {number} value - Parameter value (32-bit signed integer)
     * @returns {Buffer} Frame buffer
     */
    static buildSetParam(paramType, value) {
        const data = Buffer.alloc(5);
        data[0] = paramType;
        data.writeInt32LE(value, 1);
        return buildFrame(PROTOCOL.CMD_SET_PARAM, data);
    }
    
    /**
     * Build GET_PARAM command frame
     * @param {number} paramType - Parameter type
     * @returns {Buffer} Frame buffer
     */
    static buildGetParam(paramType) {
        const data = Buffer.from([paramType]);
        return buildFrame(PROTOCOL.CMD_GET_PARAM, data);
    }
    
    /**
     * Build SET_DAC_RAW_VOLTAGE command frame
     * @param {number} channel - Channel number (0-3)
     * @param {number} voltage - Raw voltage value (0-65535)
     * @returns {Buffer} Frame buffer
     */
    static buildSetDacRawVoltage(channel, voltage) {
        const data = Buffer.alloc(3);
        data[0] = channel;
        data.writeUInt16LE(voltage, 1);
        return buildFrame(PROTOCOL.CMD_SET_DAC_RAW_VOLTAGE, data);
    }
    
    /**
     * Ensure data is a Buffer
     * @param {*} data - Data that might be Buffer, Array, or Uint8Array
     * @returns {Buffer} Buffer object
     */
    static ensureBuffer(data) {
        if (Buffer.isBuffer(data)) {
            return data;
        } else if (Array.isArray(data)) {
            return Buffer.from(data);
        } else if (data instanceof Uint8Array) {
            return Buffer.from(data);
        } else {
            return Buffer.from(data);
        }
    }
    
    /**
     * Parse SET_PARAM response
     * @param {Buffer|Array|Uint8Array} data - Response data
     * @returns {object} Parsed response {status, paramType}
     * Response format: [status(1), paramType(1)] = 2 bytes
     */
    static parseSetParamResponse(data) {
        const buffer = ProtocolHelper.ensureBuffer(data);
        if (buffer.length < 2) {
            return null;
        }
        return {
            status: buffer[0],
            paramType: buffer[1]
        };
    }
    
    /**
     * Parse GET_PARAM response
     * @param {Buffer|Array|Uint8Array} data - Response data
     * @returns {object} Parsed response {status, paramType, value}
     */
    static parseGetParamResponse(data) {
        const buffer = ProtocolHelper.ensureBuffer(data);
        if (buffer.length < 5) {
            return null;
        }
        return {
            status: buffer[0],
            paramType: buffer[1],
            value: buffer.readInt32LE(2)
        };
    }
    
    /**
     * Parse SAVE_PARAM response
     * @param {Buffer|Array|Uint8Array} data - Response data
     * @returns {object} Parsed response {status}
     */
    static parseSaveParamResponse(data) {
        const buffer = ProtocolHelper.ensureBuffer(data);
        if (buffer.length < 1) {
            return null;
        }
        return {
            status: buffer[0]
        };
    }

    /**
     * Parse UPDATE_DAC_FROM_PARAM response
     * @param {Buffer|Array|Uint8Array} data - Response data
     * @returns {object} Parsed response {status}
     */
    static parseUpdateDacFromParamResponse(data) {
        const buffer = ProtocolHelper.ensureBuffer(data);
        if (buffer.length < 1) {
            return null;
        }
        return {
            status: buffer[0]
        };
    }
}

module.exports = {
    PROTOCOL,
    FRAME_STATE,
    calculateChecksum,
    buildFrame,
    ProtocolParser,
    ProtocolHelper
};


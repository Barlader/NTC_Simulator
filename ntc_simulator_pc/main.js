const { app, BrowserWindow, ipcMain } = require('electron');
const { SerialPort } = require('serialport');
const path = require('path');
const fs = require('fs');
const { ProtocolParser } = require('./protocol');

let mainWindow;
let serialPort = null;
let protocolParser = null;

/**
 * Wait for Vite dev server to be ready
 */
function waitForViteServer(maxAttempts = 30) {
    return new Promise((resolve, reject) => {
        const http = require('http');
        let attempts = 0;
        
        const checkServer = () => {
            attempts++;
            const req = http.get('http://localhost:5173', (res) => {
                resolve();
            });
            
            req.on('error', () => {
                if (attempts >= maxAttempts) {
                    reject(new Error('Vite dev server did not start in time'));
                } else {
                    setTimeout(checkServer, 1000);
                }
            });
        };
        
        checkServer();
    });
}

/**
 * Create main window
 */
async function createWindow() {
    mainWindow = new BrowserWindow({
        width: 1400,
        height: 900,
        webPreferences: {
            nodeIntegration: true,
            contextIsolation: false
        }
    });

    // Check if we're in development mode
    const isDev = process.env.NODE_ENV === 'development' || !app.isPackaged;
    
    if (isDev) {
        // In development, wait for Vite dev server then load
        try {
            await waitForViteServer();
            mainWindow.loadURL('http://localhost:5173');
            // Open developer tools for debugging
            mainWindow.webContents.openDevTools();
        } catch (error) {
            console.error('Failed to connect to Vite dev server:', error);
            // Fallback: try to load anyway
            mainWindow.loadURL('http://localhost:5173');
        }
    } else {
        // In production, load from built files
        mainWindow.loadFile(path.join(__dirname, 'dist/index.html'));
    }
}

/**
 * Get available serial ports
 */
ipcMain.handle('get-ports', async () => {
    try {
        const ports = await SerialPort.list();
        return ports;
    } catch (error) {
        console.error('Error listing ports:', error);
        return [];
    }
});

/**
 * Open serial port
 */
ipcMain.handle('open-port', async (event, { port, baudRate }) => {
    try {
        // Close existing port if open
        if (serialPort && serialPort.isOpen) {
            await new Promise((resolve, reject) => {
                serialPort.close((err) => {
                    if (err) {
                        reject(err.message);
                    } else {
                        resolve();
                    }
                });
            });
        }

        serialPort = new SerialPort({
            path: port,
            baudRate: parseInt(baudRate),
            autoOpen: false,
            highWaterMark: 2048,
            rtscts: false,
            xon: false,
            xoff: false
        });

        return new Promise((resolve, reject) => {
            serialPort.open((err) => {
                if (err) {
                    reject(err.message);
                } else {
                    // Initialize protocol parser
                    protocolParser = new ProtocolParser();
                    
                    // Set up ASCII character handler
                    protocolParser.onAsciiChar = (asciiString) => {
                        // Send ASCII characters to renderer process
                        if (mainWindow && !mainWindow.isDestroyed()) {
                            mainWindow.webContents.send('serial-ascii', asciiString);
                        }
                    };
                    
                    protocolParser.onFrameReceived = (frame) => {
                        // Convert Buffer to Array for IPC serialization
                        // Buffer objects need to be converted for IPC transmission
                        // Add safety check to prevent "Array buffer allocation failed" errors
                        console.log(`[Protocol] Frame received: CMD=0x${frame.cmd.toString(16).padStart(2, '0')}, dataLen=${frame.dataLen}, data.length=${frame.data ? frame.data.length : 'N/A'}`);
                        
                        let dataArray;
                        try {
                            // Check if data exists and get its length
                            const dataLength = frame.data ? (Buffer.isBuffer(frame.data) ? frame.data.length : (Array.isArray(frame.data) ? frame.data.length : 0)) : 0;
                            
                            // Check if data size is reasonable (max 1MB to prevent memory issues)
                            const MAX_FRAME_DATA_SIZE = 1024 * 1024; // 1MB
                            if (dataLength > MAX_FRAME_DATA_SIZE) {
                                console.error(`[Protocol] Frame data too large: ${dataLength} bytes, max: ${MAX_FRAME_DATA_SIZE} bytes, CMD=0x${frame.cmd.toString(16).padStart(2, '0')}`);
                                // Send error frame instead
                                const errorFrame = {
                                    cmd: frame.cmd,
                                    dataLen: 0,
                                    data: [],
                                    checksum: 0
                                };
                                mainWindow.webContents.send('serial-data', errorFrame);
                                return;
                            }
                            
                            // Convert Buffer to Array safely
                            if (Buffer.isBuffer(frame.data)) {
                                console.log(`[Protocol] Converting Buffer to Array, size: ${frame.data.length}`);
                                // For small buffers, use Array.from directly
                                // For larger buffers, convert in chunks to avoid memory issues
                                if (frame.data.length <= 10240) { // 10KB threshold
                                    dataArray = Array.from(frame.data);
                                } else {
                                    // Convert in chunks for large buffers
                                    console.log(`[Protocol] Large buffer detected, converting in chunks...`);
                                    dataArray = [];
                                    const chunkSize = 1024;
                                    for (let i = 0; i < frame.data.length; i += chunkSize) {
                                        const chunk = frame.data.slice(i, Math.min(i + chunkSize, frame.data.length));
                                        dataArray.push(...Array.from(chunk));
                                    }
                                }
                            } else if (Array.isArray(frame.data)) {
                                dataArray = frame.data;
                            } else {
                                // Try to convert
                                const tempBuffer = Buffer.from(frame.data);
                                dataArray = Array.from(tempBuffer);
                            }
                            
                            console.log(`[Protocol] Conversion successful, array length: ${dataArray.length}`);
                        } catch (error) {
                            console.error(`[Protocol] Error converting frame data to array: ${error.message}, CMD=0x${frame.cmd.toString(16).padStart(2, '0')}, dataLen=${frame.dataLen}`);
                            console.error(`[Protocol] Error stack:`, error.stack);
                            // Send error frame
                            const errorFrame = {
                                cmd: frame.cmd,
                                dataLen: 0,
                                data: [],
                                checksum: 0
                            };
                            mainWindow.webContents.send('serial-data', errorFrame);
                            return;
                        }
                        
                        const serializableFrame = {
                            cmd: frame.cmd,
                            dataLen: frame.dataLen,
                            data: dataArray,
                            checksum: frame.checksum
                        };
                        // Send frame to renderer process
                        mainWindow.webContents.send('serial-data', serializableFrame);
                    };

                    // Set up data handler with buffering
                    let dataAccumulator = Buffer.alloc(0);
                    let accumulatorTimeout = null;

                    serialPort.on('data', (data) => {
                        // Accumulate data
                        dataAccumulator = Buffer.concat([dataAccumulator, data]);

                        // Clear previous timeout
                        if (accumulatorTimeout) {
                            clearTimeout(accumulatorTimeout);
                        }

                        // Set timeout, send accumulated data after 50ms of silence
                        accumulatorTimeout = setTimeout(() => {
                            if (dataAccumulator.length > 0) {
                                // Process each byte through protocol parser
                                for (let i = 0; i < dataAccumulator.length; i++) {
                                    protocolParser.processByte(dataAccumulator[i]);
                                }
                                dataAccumulator = Buffer.alloc(0);
                            }
                        }, 50);

                        // If accumulated data exceeds 1KB, process immediately
                        if (dataAccumulator.length >= 1024) {
                            if (accumulatorTimeout) {
                                clearTimeout(accumulatorTimeout);
                                accumulatorTimeout = null;
                            }
                            // Process each byte through protocol parser
                            for (let i = 0; i < dataAccumulator.length; i++) {
                                protocolParser.processByte(dataAccumulator[i]);
                            }
                            dataAccumulator = Buffer.alloc(0);
                        }
                    });

                    serialPort.on('error', (err) => {
                        console.error('Serial port error:', err);
                        mainWindow.webContents.send('serial-error', err.message);
                    });

                    serialPort.on('close', () => {
                        console.log('Serial port closed');
                        if (protocolParser) {
                            protocolParser.destroy();
                            protocolParser = null;
                        }
                        mainWindow.webContents.send('serial-closed');
                    });

                    resolve('Port opened successfully');
                }
            });
        });
    } catch (error) {
        console.error('Error opening port:', error);
        throw error;
    }
});

/**
 * Close serial port
 */
ipcMain.handle('close-port', async () => {
    try {
        if (serialPort && serialPort.isOpen) {
            await new Promise((resolve, reject) => {
                serialPort.close((err) => {
                    if (err) {
                        reject(err.message);
                    } else {
                        if (protocolParser) {
                            protocolParser.destroy();
                            protocolParser = null;
                        }
                        resolve('Port closed successfully');
                    }
                });
            });
        }
        return 'Port closed successfully';
    } catch (error) {
        console.error('Error closing port:', error);
        throw error;
    }
});

/**
 * Send data to serial port
 */
ipcMain.handle('send-data', async (event, data) => {
    try {
        if (serialPort && serialPort.isOpen) {
            // Convert Array to Buffer if needed (IPC serializes Buffer as Array)
            const buffer = Buffer.isBuffer(data) ? data : Buffer.from(data);
            serialPort.write(buffer);
            return { success: true, message: 'Data sent successfully' };
        } else {
            return { success: false, error: 'Port not open' };
        }
    } catch (error) {
        console.error('Error sending data:', error);
        return { success: false, error: error.message };
    }
});

/**
 * Save CSV file
 */
ipcMain.handle('save-csv', async (event, { content, filename }) => {
    try {
        // Use relative path: data/ directory relative to the application directory
        // __dirname points to the directory where main.js is located (ntc_simulator_pc)
        const dataDir = path.join(__dirname, 'data');
        
        // Ensure data directory exists
        if (!fs.existsSync(dataDir)) {
            fs.mkdirSync(dataDir, { recursive: true });
        }

        const filePath = path.join(dataDir, filename);

        // If file doesn't exist, write header
        if (!fs.existsSync(filePath)) {
            await fs.promises.writeFile(filePath, content);
        } else {
            // If file exists, append data (without header)
            const dataLine = content.split('\n')[1];
            await fs.promises.appendFile(filePath, '\n' + dataLine);
        }

        console.log(`CSV file saved to: ${filePath}`);
        return { success: true, filePath, filename };
    } catch (error) {
        console.error('Error saving CSV:', error);
        throw error;
    }
});

/**
 * Read file
 */
ipcMain.handle('read-file', async (event, filePath) => {
    try {
        const data = await fs.promises.readFile(filePath);
        return { success: true, data };
    } catch (error) {
        console.error('Error reading file:', error);
        return { success: false, error: error.message };
    }
});

/**
 * Write file
 */
ipcMain.handle('write-file', async (event, { filePath, data }) => {
    try {
        await fs.promises.writeFile(filePath, data);
        return { success: true };
    } catch (error) {
        console.error('Error writing file:', error);
        return { success: false, error: error.message };
    }
});

/**
 * Save binary file
 */
ipcMain.handle('save-binary', async (event, { data, filename }) => {
    try {
        // Use relative path: data/ directory relative to the application directory
        // __dirname points to the directory where main.js is located (ntc_simulator_pc)
        const dataDir = path.join(__dirname, 'data');
        if (!fs.existsSync(dataDir)) {
            fs.mkdirSync(dataDir, { recursive: true });
        }
        
        const filePath = path.join(dataDir, filename);
        
        // Handle different data types:
        // - Buffer object (from toJSON()): {type: 'Buffer', data: [...]}
        // - Uint8Array
        // - Array
        // - Buffer (direct)
        let buffer;
        if (data && typeof data === 'object' && data.type === 'Buffer' && Array.isArray(data.data)) {
            // Reconstruct Buffer from JSON format {type: 'Buffer', data: [...]}
            buffer = Buffer.from(data.data);
        } else if (Buffer.isBuffer(data)) {
            buffer = data;
        } else if (data instanceof Uint8Array) {
            buffer = Buffer.from(data);
        } else if (Array.isArray(data)) {
            buffer = Buffer.from(data);
        } else {
            // Try to convert to Buffer
            buffer = Buffer.from(data);
        }
        
        await fs.promises.writeFile(filePath, buffer);
        
        console.log(`Binary file saved to: ${filePath}`);
        return { success: true, filePath };
    } catch (error) {
        console.error('Error saving binary file:', error);
        return { success: false, error: error.message };
    }
});

// App event handlers
app.whenReady().then(createWindow);

app.on('window-all-closed', () => {
    if (process.platform !== 'darwin') {
        app.quit();
    }
});

app.on('activate', () => {
    if (BrowserWindow.getAllWindows().length === 0) {
        createWindow();
    }
});

// Cleanup on exit
app.on('before-quit', () => {
    if (protocolParser) {
        protocolParser.destroy();
        protocolParser = null;
    }
    if (serialPort && serialPort.isOpen) {
        serialPort.close();
    }
});


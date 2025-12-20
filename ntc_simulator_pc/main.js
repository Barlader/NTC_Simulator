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
                    protocolParser.onFrameReceived = (frame) => {
                        // Convert Buffer to Array for IPC serialization
                        // Buffer objects need to be converted for IPC transmission
                        const serializableFrame = {
                            cmd: frame.cmd,
                            dataLen: frame.dataLen,
                            data: Array.from(frame.data), // Convert Buffer to Array for IPC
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
                        mainWindow.webContents.send('serial-closed');
                        protocolParser = null;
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
                        protocolParser = null;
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
        const dataDir = path.join(process.cwd(), 'data');
        
        // Ensure data directory exists
        if (!fs.existsSync(dataDir)) {
            fs.mkdirSync(dataDir);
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
    if (serialPort && serialPort.isOpen) {
        serialPort.close();
    }
});


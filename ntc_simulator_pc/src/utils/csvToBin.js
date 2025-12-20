/**
 * @file csvToBin.js
 * @brief Convert NTC CSV file to binary format
 * 
 * Binary format structure:
 * - magic_code: 0xAA55 (2 bytes, uint16_t)
 * - name[12]: 12 bytes (string, null-terminated)
 * - start_temp: int16_t (2 bytes)
 * - step_sum: int16_t (2 bytes)
 * - resistance[]: uint32_t array (4 bytes per value, unit: Ohm)
 */

/**
 * Convert CSV text to binary buffer
 * @param {string} csvText - CSV file content
 * @param {string} name - Table name (max 11 characters, will be null-terminated)
 * @returns {Buffer} Binary buffer
 */
export function csvToBin(csvText, name = 'NTC_TABLE') {
  // Parse CSV
  const lines = csvText.trim().split('\n');
  if (lines.length < 2) {
    throw new Error('CSV文件格式错误：至少需要表头和一行数据');
  }

  // Skip header line
  const dataLines = lines.slice(1).filter(line => line.trim().length > 0);
  if (dataLines.length === 0) {
    throw new Error('CSV文件格式错误：没有数据行');
  }

  // Parse data
  const data = [];
  let startTemp = null;
  
  for (const line of dataLines) {
    const parts = line.split(',');
    if (parts.length < 2) {
      continue; // Skip invalid lines
    }
    
    const temp = parseInt(parts[0].trim(), 10);
    const resistanceFloat = parseFloat(parts[1].trim());
    
    if (isNaN(temp) || isNaN(resistanceFloat)) {
      continue; // Skip invalid data
    }
    
    // Convert resistance to uint32_t (round to nearest integer, unit: Ohm)
    const resistance = Math.round(resistanceFloat);
    if (resistance < 0 || resistance > 0xFFFFFFFF) {
      throw new Error(`电阻值超出范围: ${resistanceFloat}Ω (uint32_t范围: 0-4294967295)`);
    }
    
    if (startTemp === null) {
      startTemp = temp;
    }
    
    data.push({ temp, resistance });
  }

  if (data.length === 0) {
    throw new Error('CSV文件格式错误：没有有效数据');
  }

  // Validate temperature sequence (should be consecutive)
  for (let i = 0; i < data.length; i++) {
    const expectedTemp = startTemp + i;
    if (data[i].temp !== expectedTemp) {
      throw new Error(`温度序列不连续：期望 ${expectedTemp}°C，实际 ${data[i].temp}°C`);
    }
  }

  const stepSum = data.length;
  const startTempValue = startTemp;

  // Prepare name (max 11 chars + null terminator = 12 bytes)
  const nameBytes = Buffer.alloc(12, 0);
  const nameStr = name.substring(0, 11);
  nameBytes.write(nameStr, 0, 'ascii');

  // Calculate buffer size
  // magic_code(2) + name[12](12) + start_temp(2) + step_sum(2) + resistance[](4 * stepSum)
  const bufferSize = 2 + 12 + 2 + 2 + (4 * stepSum);
  const buffer = Buffer.alloc(bufferSize);

  let offset = 0;

  // Write magic_code (0xAA55)
  buffer.writeUInt16LE(0xAA55, offset);
  offset += 2;

  // Write name[12]
  nameBytes.copy(buffer, offset);
  offset += 12;

  // Write start_temp (int16_t)
  buffer.writeInt16LE(startTempValue, offset);
  offset += 2;

  // Write step_sum (int16_t)
  buffer.writeInt16LE(stepSum, offset);
  offset += 2;

  // Write resistance array (uint32_t, 4 bytes each, unit: Ohm)
  for (const item of data) {
    buffer.writeUInt32LE(item.resistance, offset);
    offset += 4;
  }

  return buffer;
}

/**
 * Read CSV file and convert to binary
 * @param {File} csvFile - CSV file object
 * @param {string} name - Table name
 * @returns {Promise<Buffer>} Binary buffer
 * @note Resistance values are stored as uint32_t (rounded to nearest integer, unit: Ohm)
 */
export async function csvFileToBin(csvFile, name = 'NTC_TABLE') {
  return new Promise((resolve, reject) => {
    const reader = new FileReader();
    reader.onload = (e) => {
      try {
        const csvText = e.target.result;
        const binBuffer = csvToBin(csvText, name);
        resolve(binBuffer);
      } catch (error) {
        reject(error);
      }
    };
    reader.onerror = () => {
      reject(new Error('读取CSV文件失败'));
    };
    reader.readAsText(csvFile, 'utf-8');
  });
}


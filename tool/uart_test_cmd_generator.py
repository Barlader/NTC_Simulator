#!/usr/bin/env python3
"""
UART Protocol Test Command Generator
Generate test commands with correct CRC8 checksum
"""

def crc8_ccitt(data):
    """Calculate CRC8-CCITT checksum"""
    crc = 0x00
    for byte in data:
        crc ^= byte
        for _ in range(8):
            if crc & 0x80:
                crc = (crc << 1) ^ 0x07
            else:
                crc <<= 1
            crc &= 0xFF
    return crc

def generate_command(cmd, data):
    """
    Generate complete command frame with CRC8
    Returns hex string for copy-paste
    """
    frame_header = [0xAA, 0x55]
    cmd_byte = [cmd]
    data_len = [len(data)]
    
    # CRC calculation range: cmd + len + data
    crc_data = cmd_byte + data_len + data
    crc = crc8_ccitt(crc_data)
    
    # Complete frame: header + cmd + len + data + crc
    frame = frame_header + cmd_byte + data_len + data + [crc]
    
    # Format for display
    hex_str = ' '.join([f'{b:02X}' for b in frame])
    hex_compact = ''.join([f'{b:02X}' for b in frame])
    
    return hex_str, hex_compact, frame

# Test commands
print("=" * 60)
print("UART Protocol Test Commands")
print("=" * 60)
print()

# 1. GET_PARAM - Read CH0 config
print("1. GET_PARAM - Read CH0 Configuration")
hex_str, hex_compact, frame = generate_command(0x02, [0x01])
print(f"   Command: {hex_str}")
print(f"   Compact: {hex_compact}")
print(f"   Expected Response: AA 55 82 0A 00 [9 bytes data] [CRC8]")
print()

# 2. GET_PARAM - Read backlight
print("2. GET_PARAM - Read Backlight Brightness")
hex_str, hex_compact, frame = generate_command(0x02, [0x05])
print(f"   Command: {hex_str}")
print(f"   Compact: {hex_compact}")
print()

# 3. SET_TEMP - Set CH0 to 25.0°C (250 = 0x00FA)
print("3. SET_TEMP - Set CH0 Temperature to 25.0°C")
temp_value = 250  # 25.0°C * 10
data = [0x00, temp_value & 0xFF, (temp_value >> 8) & 0xFF]
hex_str, hex_compact, frame = generate_command(0x06, data)
print(f"   Command: {hex_str}")
print(f"   Compact: {hex_compact}")
print(f"   Temperature: {temp_value/10}°C")
print()

# 4. SET_RESISTANCE - Set CH0 to 10000Ω
print("4. SET_RESISTANCE - Set CH0 Resistance to 10000Ω")
resistance = 10000
data = [0x00]
data += [(resistance >> 0) & 0xFF]
data += [(resistance >> 8) & 0xFF]
data += [(resistance >> 16) & 0xFF]
data += [(resistance >> 24) & 0xFF]
hex_str, hex_compact, frame = generate_command(0x07, data)
print(f"   Command: {hex_str}")
print(f"   Compact: {hex_compact}")
print(f"   Resistance: {resistance}Ω")
print()

# 5. SET_REF_VOLTAGE - Set system voltage to 3300mV
print("5. SET_REF_VOLTAGE - Set System Voltage to 3300mV")
voltage = 3300
data = [0xFF]  # System voltage
data += [(voltage >> 0) & 0xFF]
data += [(voltage >> 8) & 0xFF]
data += [(voltage >> 16) & 0xFF]
data += [(voltage >> 24) & 0xFF]
hex_str, hex_compact, frame = generate_command(0x08, data)
print(f"   Command: {hex_str}")
print(f"   Compact: {hex_compact}")
print(f"   Voltage: {voltage}mV")
print()

# 6. SET_PARAM - Set CH0 configuration
print("6. SET_PARAM - Set CH0 Configuration")
pullup_resistor = 10000
ref_voltage = 3300
ntc_index = 0x00
data = [0x01]  # Parameter type: CH0
# Pullup resistor (4 bytes, little endian)
data += [(pullup_resistor >> 0) & 0xFF]
data += [(pullup_resistor >> 8) & 0xFF]
data += [(pullup_resistor >> 16) & 0xFF]
data += [(pullup_resistor >> 24) & 0xFF]
# Reference voltage (4 bytes, little endian)
data += [(ref_voltage >> 0) & 0xFF]
data += [(ref_voltage >> 8) & 0xFF]
data += [(ref_voltage >> 16) & 0xFF]
data += [(ref_voltage >> 24) & 0xFF]
# NTC index
data += [ntc_index]
hex_str, hex_compact, frame = generate_command(0x01, data)
print(f"   Command: {hex_str}")
print(f"   Compact: {hex_compact}")
print(f"   Pullup: {pullup_resistor}Ω, Ref Voltage: {ref_voltage}mV, NTC Index: {ntc_index}")
print()

print("=" * 60)
print("Quick Copy Commands (for serial port assistant):")
print("=" * 60)
print()
print("1. Read CH0 Config:")
_, hex_compact, _ = generate_command(0x02, [0x01])
print(f"   {hex_compact}")
print()
print("2. Set CH0 Temp to 25°C:")
temp_value = 250
data = [0x00, temp_value & 0xFF, (temp_value >> 8) & 0xFF]
_, hex_compact, _ = generate_command(0x06, data)
print(f"   {hex_compact}")
print()
print("3. Set CH0 Resistance to 10kΩ:")
resistance = 10000
data = [0x00, (resistance >> 0) & 0xFF, (resistance >> 8) & 0xFF,
        (resistance >> 16) & 0xFF, (resistance >> 24) & 0xFF]
_, hex_compact, _ = generate_command(0x07, data)
print(f"   {hex_compact}")
print()


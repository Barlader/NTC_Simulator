#ifndef _MCP4728_H_
#define _MCP4728_H_

#include <stdint.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/i2c.h>

/* MCP4728 I2C base address */
#define MCP4728_I2C_ADDR_BASE		0x60
#define MCP4728_I2C_ADDR_MASK		0x07

/* MCP4728 register addresses */
#define MCP4728_CMD_WRITE_DAC		0x40
#define MCP4728_CMD_WRITE_DAC_EEPROM	0x60

/* MCP4728 channel selection */
#define MCP4728_CHANNEL_A		0x00
#define MCP4728_CHANNEL_B		0x01
#define MCP4728_CHANNEL_C		0x02
#define MCP4728_CHANNEL_D		0x03

/* MCP4728 DAC resolution (12-bit) */
#define MCP4728_DAC_RESOLUTION		12
#define MCP4728_DAC_MAX_VALUE		0x0FFF

/**
 * @brief MCP4728 reference voltage type
 */
enum mcp4728_vref_type {
	MCP4728_VREF_2048 = 0,	/* Internal 2.048V reference, x1 gain (LSB = 2.048V/4096 = 0.5mV) */
	MCP4728_VREF_4096 = 1,	/* Internal 2.048V reference, x2 gain (LSB = 4.096V/4096 = 1mV) */
	MCP4728_VREF_5000 = 2,	/* VDD reference (5V), x1 gain (LSB = 5V/4096 ≈ 1.22mV) */
};

/**
 * @brief Initialize MCP4728 DAC module
 * @return 0 on success, negative error code on failure
 */
int mcp4728_init(void);

/**
 * @brief Test I2C communication with MCP4728
 * @param addr I2C address of the MCP4728 device
 * @return 0 on success, negative error code on failure
 */
int mcp4728_test_i2c(uint8_t addr);

/**
 * @brief Update output voltages for channels A, B, C, D
 *
 * This uses MCP4728 fast write-like frame (8 bytes total):
 * two bytes per channel (A, B, C, D), each 12-bit value (MSB first),
 * where the upper data byte uses only the lower 4 bits.
 * Default reference/gain/power settings are preserved.
 *
 * @param va 12-bit value for channel A (0..0x0FFF)
 * @param vb 12-bit value for channel B (0..0x0FFF)
 * @param vc 12-bit value for channel C (0..0x0FFF)
 * @param vd 12-bit value for channel D (0..0x0FFF)
 * @return 0 on success, negative error code on failure
 */
int mcp4728_fast_write_all(uint16_t va, uint16_t vb, uint16_t vc, uint16_t vd);

/**
 * @brief Update DAC outputs by sending a short update command.
 *
 * This function writes two bytes {0x00, 0x08} to the device,
 * which triggers an output update per device-specific protocol.
 *
 * @return 0 on success, negative error code on failure
 */
int mcp4728_update_output(void);

/**
 * @brief Write a single channel DAC value with immediate output using single-write command.
 *
 * Uses MCP4728 single-write command format:
 * - 1st Byte: Device address
 * - 2nd Byte: Single-write command (01011) + Channel select (DAC1 DAC0) + UDAC (0)
 * - 3rd Byte: VREF + PD1 PD0 (00=normal) + Gx + D11 D10 D9 D8
 * - 4th Byte: D7 D6 D5 D4 D3 D2 D1 D0
 *
 * @param channel Channel index (0..3) or MCP4728_CHANNEL_A..D
 * @param value 12-bit DAC value (0..0x0FFF)
 * @param vref_type Reference voltage type (MCP4728_VREF_2048, MCP4728_VREF_4096, or MCP4728_VREF_5000)
 * @return 0 on success, negative error code on failure
 */
int mcp4728_write_channel(uint8_t channel, uint16_t value, enum mcp4728_vref_type vref_type);

/**
 * @brief Perform General Call Software Reset on the I2C bus.
 *
 * Sends General Call address (0x00) with data byte 0x06, which requests
 * all compliant devices to perform a software reset per I2C spec.
 *
 * @return 0 on success, negative error code on failure
 */
int mcp4728_software_reset(void);

/**
 * @brief Write voltage reference selection bits for all 4 channels
 *
 * Uses MCP4728 write command format (FIGURE 5-12):
 * - 1st Byte: Device address
 * - 2nd Byte: C2 C1 C0 X VREF_A VREF_B VREF_C VREF_D
 *   Command: C2=1, C1=0, C0=0 => 0xC0
 *   VREF: 0=VDD, 1=Internal 2.048V
 *
 * @param vref_a VREF bit for channel A (0=VDD, 1=Internal 2.048V)
 * @param vref_b VREF bit for channel B (0=VDD, 1=Internal 2.048V)
 * @param vref_c VREF bit for channel C (0=VDD, 1=Internal 2.048V)
 * @param vref_d VREF bit for channel D (0=VDD, 1=Internal 2.048V)
 * @return 0 on success, negative error code on failure
 */
int mcp4728_write_vref_all(uint8_t vref_a, uint8_t vref_b, uint8_t vref_c, uint8_t vref_d);

/**
 * @brief Write gain selection bits for all 4 channels
 *
 * Uses MCP4728 write command format (FIGURE 5-14):
 * - 1st Byte: Device address
 * - 2nd Byte: C2 C1 C0 X Gx_A Gx_B Gx_C Gx_D
 *   Command: C2=1, C1=1, C0=0 => 0xE0
 *   Gx: 0=x1 gain, 1=x2 gain
 *
 * @param gain_a Gain bit for channel A (0=x1, 1=x2)
 * @param gain_b Gain bit for channel B (0=x1, 1=x2)
 * @param gain_c Gain bit for channel C (0=x1, 1=x2)
 * @param gain_d Gain bit for channel D (0=x1, 1=x2)
 * @return 0 on success, negative error code on failure
 */
int mcp4728_write_gain_all(uint8_t gain_a, uint8_t gain_b, uint8_t gain_c, uint8_t gain_d);

#endif /* _MCP4728_H_ */


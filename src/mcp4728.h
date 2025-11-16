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
 * @brief Write a single channel DAC value with immediate output (UDAC=0).
 *
 * Frame (3 bytes total):
 * - Command/Channel: 0b01011 U DAC1 DAC0 (0x58 | (U<<2) | channel)
 *   U = 0 for immediate output
 *   channel = 0(A),1(B),2(C),3(D)
 * - High byte: PD1 PD0 Gx D11 D10 D9 D8 (PD=00 normal; Gx=0 x1, 1 x2)
 * - Low byte:  D7..D0
 *
 * @param channel Channel index (0..3) or MCP4728_CHANNEL_A..D
 * @param value 12-bit DAC value (0..0x0FFF)
 * @param gain_x2 0 for x1 gain, non-zero for x2 gain
 * @return 0 on success, negative error code on failure
 */
int mcp4728_write_channel(uint8_t channel, uint16_t value, uint8_t gain_x2);

/**
 * @brief Perform General Call Software Reset on the I2C bus.
 *
 * Sends General Call address (0x00) with data byte 0x06, which requests
 * all compliant devices to perform a software reset per I2C spec.
 *
 * @return 0 on success, negative error code on failure
 */
int mcp4728_software_reset(void);

#endif /* _MCP4728_H_ */


#include "mcp4728.h"

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/i2c.h>

static const struct device *i2c_dev = DEVICE_DT_GET(DT_ALIAS(my_i2c_bus));
static uint8_t mcp4728_addr = MCP4728_I2C_ADDR_BASE;
static bool mcp4728_initialized = false;

/**
 * @brief Initialize MCP4728 DAC module
 * @return 0 on success, negative error code on failure
 */
int mcp4728_init(void)
{
	if (!device_is_ready(i2c_dev)) {
		printk("MCP4728: I2C device not ready\r\n");
		return -ENODEV;
	}

	mcp4728_initialized = true;
	printk("MCP4728: Initialized successfully\r\n");

	return 0;
}

/**
 * @brief Perform General Call Software Reset on the I2C bus
 *
 * Sends address 0x00 with data 0x06 per I2C general call reset.
 *
 * @return 0 on success, negative error code on failure
 */
int mcp4728_software_reset(void)
{
	int ret;
	uint8_t buf[2] = { 0x00, 0x06 };

	if (!mcp4728_initialized) {
		return -ENODEV;
	}
	if (!device_is_ready(i2c_dev)) {
		return -ENODEV;
	}

	ret = i2c_write(i2c_dev, buf, sizeof(buf), 0x00);
	if (ret != 0) {
		return -EIO;
	}

	return 0;
}

/**
 * @brief Test I2C communication with MCP4728
 * @param addr I2C address of the MCP4728 device
 * @return 0 on success, negative error code on failure
 */
int mcp4728_test_i2c(uint8_t addr)
{
	int ret;

	if (!mcp4728_initialized) {
		printk("MCP4728: Module not initialized\r\n");
		return -ENODEV;
	}

	if (!device_is_ready(i2c_dev)) {
		printk("MCP4728: I2C device not ready\r\n");
		return -ENODEV;
	}

	/* Check if address is in valid range (0x60-0x67) */
	if ((addr < MCP4728_I2C_ADDR_BASE) ||
	    (addr > (MCP4728_I2C_ADDR_BASE | MCP4728_I2C_ADDR_MASK))) {
		printk("MCP4728: Invalid I2C address 0x%02X\r\n", addr);
		return -EINVAL;
	}

	/* Probe I2C device by writing 0 bytes (check ACK) */
	ret = i2c_write(i2c_dev, NULL, 0, addr);
	if (ret != 0) {
		printk("MCP4728: I2C test failed at address 0x%02X, error: %d\r\n",
		       addr, ret);
		return ret;
	}

	printk("MCP4728: I2C test successful at address 0x%02X\r\n", addr);

	return 0;
}

/**
 * @brief Update output voltages for channels A, B, C, D
 *
 * Frame: [0x40] + 8 data bytes (MSB first) for A,B,C,D respectively.
 * For each channel: upper = (value >> 8) & 0x0F, lower = value & 0xFF.
 */
int mcp4728_fast_write_all(uint16_t va, uint16_t vb, uint16_t vc, uint16_t vd)
{
	uint8_t buf[8] = {0};

	if (!mcp4728_initialized) {
		return -ENODEV;
	}
	if (!device_is_ready(i2c_dev)) {
		return -ENODEV;
	}

	/* Clamp to 12-bit range */
	va &= MCP4728_DAC_MAX_VALUE;
	vb &= MCP4728_DAC_MAX_VALUE;
	vc &= MCP4728_DAC_MAX_VALUE;
	vd &= MCP4728_DAC_MAX_VALUE;

	/* Command: Write DAC input registers (multi-write) */
	/* A */
	buf[0] = (uint8_t)((va >> 8) & 0x0F);
	buf[1] = (uint8_t)(va & 0xFF);
	/* B */
	buf[2] = (uint8_t)((vb >> 8) & 0x0F);
	buf[3] = (uint8_t)(vb & 0xFF);
	/* C */
	buf[4] = (uint8_t)((vc >> 8) & 0x0F);
	buf[5] = (uint8_t)(vc & 0xFF);
	/* D */
	buf[6] = (uint8_t)((vd >> 8) & 0x0F);
	buf[7] = (uint8_t)(vd & 0xFF);

	if (i2c_write(i2c_dev, buf, sizeof(buf), mcp4728_addr) != 0) {
		printk("MCP4728: Write failed\r\n");
		return -EIO;
	}
	
	return 0;
}


/**
 * @brief Write a single channel with immediate update (UDAC=0)
 *
 * Command byte: 0b01011 U DAC1 DAC0  => 0x58 | (U<<2) | (channel & 0x03)
 * U is fixed to 0 here for immediate output.
 *
 * High data byte layout: PD1 PD0 Gx D11 D10 D9 D8
 * - PD1:PD0 = 00 (normal operation)
 * - Gx = 0 (x1) or 1 (x2)
 * - D11..D8 = upper 4 bits of the 12-bit value
 *
 * Low data byte: D7..D0
 */
int mcp4728_write_channel(uint8_t channel, uint16_t value, uint8_t gain_x2)
{
	uint8_t buf[3];

	if (!mcp4728_initialized) {
		return -ENODEV;
	}
	if (!device_is_ready(i2c_dev)) {
		return -ENODEV;
	}

	/* Validate channel */
	if (channel > 3U) {
		return -EINVAL;
	}

	/* Clamp to 12-bit */
	value &= MCP4728_DAC_MAX_VALUE;

	/* Command/Channel byte: 0x58 | (U<<2) | channel, U=0 for immediate */
	buf[0] = (uint8_t)(0x58 | (channel & 0x03));

	/* High data byte: PD1=0, PD0=0, Gx, D11..D8 */
	buf[1] = (uint8_t)(((gain_x2 ? 1U : 0U) << 5) | ((value >> 8) & 0x0F));

	/* Low data byte */
	buf[2] = (uint8_t)(value & 0xFF);

	if (i2c_write(i2c_dev, buf, sizeof(buf), mcp4728_addr) != 0) {
		return -EIO;
	}

	return 0;
}

/**
 * @brief Send short update command to refresh DAC outputs
 *
 * Writes two bytes {0x00, 0x08} to the device to trigger an output update.
 *
 * @return 0 on success, negative error code on failure
 */
int mcp4728_update_output(void)
{
	int ret;
	uint8_t buf[2] = { 0x00, 0x08 };

	if (!mcp4728_initialized) {
		return -ENODEV;
	}
	if (!device_is_ready(i2c_dev)) {
		return -ENODEV;
	}

	ret = i2c_write(i2c_dev, buf, sizeof(buf), mcp4728_addr);
	if (ret != 0) {
		return -EIO;
	}

	return 0;
}
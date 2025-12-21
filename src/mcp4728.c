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
 * @brief Write a single channel with immediate update using single-write command
 *
 * Single-write command format (4 bytes):
 * - 1st Byte: Device address (handled by i2c_write)
 * - 2nd Byte: Single-write command (01011) + Channel select (DAC1 DAC0) + UDAC (0)
 *   Bits: C2 C1 C0 W1 W0 DAC1 DAC0 UDAC
 *   Single-write: C2=0, C1=1, C0=0, W1=1, W0=1 => bits 7-3 = 01011 = 0x58
 *   UDAC=0 for immediate update
 *   Channel: DAC1 DAC0 (bits 1-0)
 * - 3rd Byte: VREF + PD1 PD0 + Gx + D11 D10 D9 D8
 *   VREF: 0=VDD, 1=Internal 2.048V (per datasheet)
 *   PD1 PD0: 00=normal mode
 *   Gx: 0=x1 gain, 1=x2 gain
 * - 4th Byte: D7 D6 D5 D4 D3 D2 D1 D0
 *
 * @param channel Channel index (0..3) or MCP4728_CHANNEL_A..D
 * @param value 12-bit DAC value (0..0x0FFF)
 * @param vref_type Reference voltage type
 * @return 0 on success, negative error code on failure
 */
int mcp4728_write_channel(uint8_t channel, uint16_t value, enum mcp4728_vref_type vref_type)
{
	uint8_t buf[3];
	uint8_t vref_bit, gain_bit;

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

	/* Validate vref_type */
	if (vref_type > MCP4728_VREF_5000) {
		return -EINVAL;
	}

	/* Clamp to 12-bit */
	value &= MCP4728_DAC_MAX_VALUE;

	/* Configure VREF and gain bits based on vref_type */
	switch (vref_type) {
	case MCP4728_VREF_2048:
		/* Internal 2.048V reference, x1 gain */
		vref_bit = 0;  /* Use internal VREF */
		gain_bit = 0;  /* x1 gain */
		break;
	case MCP4728_VREF_4096:
		/* Internal 2.048V reference, x2 gain */
		vref_bit = 0;  /* Use internal VREF */
		gain_bit = 1;  /* x2 gain */
		break;
	case MCP4728_VREF_5000:
		/* VDD reference (5V), x1 gain */
		vref_bit = 1;  /* Use VDD */
		gain_bit = 0;  /* x1 gain */
		break;
	default:
		return -EINVAL;
	}

	/* 2nd Byte: Multi-write command + Channel select + UDAC (0) */
    /* Multi-write command: C2=0, C1=1, C0=0, W1=0, W2=0 => bits 7-3 = 01000 */
	/* Channel: DAC1 DAC0 (bits 1-0) */
	/* UDAC: 0 (bit 2) for immediate update */
    /* Format: C2 C1 C0 W1 W2 DAC1 DAC0 UDAC */
	buf[0] = (uint8_t)(0x40 | ((channel & 0x03) << 1) | 0x00);

	/* 3rd Byte: VREF (bit 7) + PD1 PD0 (bits 6-5, 00=normal) + Gx (bit 4) + D11..D8 (bits 3-0) */
	/* Bit layout: [7] = VREF, [6:5] = PD1 PD0 (00=normal), [4] = Gx, [3:0] = D11..D8 */
	buf[1] = (uint8_t)((vref_bit << 7) | (0x00 << 5) | (gain_bit << 4) | ((value >> 8) & 0x0F));

	/* 4th Byte: D7..D0 */
	buf[2] = (uint8_t)(value & 0xFF);

	/* Debug: Print command bytes and configuration */
	printk("MCP4728: Write channel %d: value=0x%04X (%u), vref_type=%d, vref_bit=%d, gain_bit=%d\r\n",
	       channel, value, value, vref_type, vref_bit, gain_bit);
	printk("MCP4728: Command bytes: [0x%02X, 0x%02X, 0x%02X]\r\n", buf[0], buf[1], buf[2]);
	
	/* Calculate expected output voltage for verification */
	int32_t expected_vref_mv;
	switch (vref_type) {
	case MCP4728_VREF_2048:
		expected_vref_mv = 2048;
		break;
	case MCP4728_VREF_4096:
		expected_vref_mv = 4096;
		break;
	case MCP4728_VREF_5000:
		expected_vref_mv = 5000;
		break;
	default:
		expected_vref_mv = 5000;
		break;
	}
	int64_t expected_vout_mv = ((int64_t)value * (int64_t)expected_vref_mv) / 4096LL;
	printk("MCP4728: Expected Vout = (%u * %d) / 4096 = %lld mV\r\n",
	       value, expected_vref_mv, expected_vout_mv);

	if (i2c_write(i2c_dev, buf, sizeof(buf), mcp4728_addr) != 0) {
		printk("MCP4728: I2C write failed for channel %d\r\n", channel);
		return -EIO;
	}

	printk("MCP4728: Channel %d write successful\r\n", channel);
	return 0;
}

/**
 * @brief Write voltage reference selection bits for all 4 channels
 *
 * Command format (FIGURE 5-12):
 * - 1st Byte: Device address (handled by i2c_write)
 * - 2nd Byte: C2 C1 C0 X VREF_A VREF_B VREF_C VREF_D
 *   Command: C2=1, C1=0, C0=0 => bits 7-5 = 110 = 0xC0
 *   X: don't care (bit 4)
 *   VREF bits: 0=VDD, 1=Internal 2.048V
 *
 * @param vref_a VREF bit for channel A (0=VDD, 1=Internal 2.048V)
 * @param vref_b VREF bit for channel B (0=VDD, 1=Internal 2.048V)
 * @param vref_c VREF bit for channel C (0=VDD, 1=Internal 2.048V)
 * @param vref_d VREF bit for channel D (0=VDD, 1=Internal 2.048V)
 * @return 0 on success, negative error code on failure
 */
int mcp4728_write_vref_all(uint8_t vref_a, uint8_t vref_b, uint8_t vref_c, uint8_t vref_d)
{
	uint8_t buf[1];

	if (!mcp4728_initialized) {
		return -ENODEV;
	}
	if (!device_is_ready(i2c_dev)) {
		return -ENODEV;
	}

	/* Command: C2=1, C1=0, C0=0 => 0x80 */
	/* Format: C2 C1 C0 X VREF_A VREF_B VREF_C VREF_D */
	/* Bit layout: [7:5] = 100 (command), [4] = X (don't care), [3:0] = VREF_A VREF_B VREF_C VREF_D */
	buf[0] = (uint8_t)(0x80 | 
			  ((vref_a & 0x01) << 3) |
			  ((vref_b & 0x01) << 2) |
			  ((vref_c & 0x01) << 1) |
			  (vref_d & 0x01));

	printk("MCP4728: Write VREF all: A=%d, B=%d, C=%d, D=%d (0=VDD, 1=Internal 2.048V)\r\n",
	       vref_a, vref_b, vref_c, vref_d);
	printk("MCP4728: Command byte: 0x%02X\r\n", buf[0]);

	if (i2c_write(i2c_dev, buf, sizeof(buf), mcp4728_addr) != 0) {
		printk("MCP4728: Write VREF all failed\r\n");
		return -EIO;
	}

	printk("MCP4728: Write VREF all successful\r\n");
	return 0;
}

/**
 * @brief Write gain selection bits for all 4 channels
 *
 * Command format (FIGURE 5-14):
 * - 1st Byte: Device address (handled by i2c_write)
 * - 2nd Byte: C2 C1 C0 X Gx_A Gx_B Gx_C Gx_D
 *   Command: C2=1, C1=1, C0=0 => bits 7-5 = 111 = 0xE0
 *   X: don't care (bit 4)
 *   Gx bits: 0=x1 gain, 1=x2 gain
 *
 * @param gain_a Gain bit for channel A (0=x1, 1=x2)
 * @param gain_b Gain bit for channel B (0=x1, 1=x2)
 * @param gain_c Gain bit for channel C (0=x1, 1=x2)
 * @param gain_d Gain bit for channel D (0=x1, 1=x2)
 * @return 0 on success, negative error code on failure
 */
int mcp4728_write_gain_all(uint8_t gain_a, uint8_t gain_b, uint8_t gain_c, uint8_t gain_d)
{
	uint8_t buf[1];

	if (!mcp4728_initialized) {
		return -ENODEV;
	}
	if (!device_is_ready(i2c_dev)) {
		return -ENODEV;
	}

	/* Command: C2=1, C1=1, C0=0 => 0xC0 */
	/* Format: C2 C1 C0 X Gx_A Gx_B Gx_C Gx_D */
	/* Bit layout: [7:5] = 110 (command), [4] = X (don't care), [3:0] = Gx_A Gx_B Gx_C Gx_D */
	buf[0] = (uint8_t)(0xC0 |
			  ((gain_a & 0x01) << 3) |
			  ((gain_b & 0x01) << 2) |
			  ((gain_c & 0x01) << 1) |
			  (gain_d & 0x01));

	printk("MCP4728: Write Gain all: A=%d, B=%d, C=%d, D=%d (0=x1, 1=x2)\r\n",
	       gain_a, gain_b, gain_c, gain_d);
	printk("MCP4728: Command byte: 0x%02X\r\n", buf[0]);

	if (i2c_write(i2c_dev, buf, sizeof(buf), mcp4728_addr) != 0) {
		printk("MCP4728: Write Gain all failed\r\n");
		return -EIO;
	}

	printk("MCP4728: Write Gain all successful\r\n");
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
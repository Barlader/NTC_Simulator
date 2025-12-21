#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/printk.h>
#include <zephyr/drivers/clock_control.h>
#include <math.h>
#include <stdlib.h>

#include <zephyr/dt-bindings/input/input-event-codes.h>

#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/spi.h>

#include <zephyr/devicetree.h>
#include "key.h"
#include "encoder.h"
#include "input.h"
#include "tmr_cnt.h"
#include "mcp4728.h"
#include "storage_test.h"
#include "mcp4728_test.h"
#include "st7735s.h"
#include "uart_protocol.h"
#include "mcp4728_task.h"
#include "mcp4728_zbus.h"
#include "statemachine_task.h"
#include "ntc_storage.h"
#include "parameter.h"
#include "ntc_table_manager.h"
#include <zephyr/zbus/zbus.h>

static const struct device *clk = DEVICE_DT_GET(DT_NODELABEL(rcc));
static const struct device *i2c_dev = DEVICE_DT_GET(DT_ALIAS(my_i2c_bus));

/* Global buffer for NTC table data reading (1.1kB = 1126 bytes) */
#define NTC_TABLE_DATA_BUF_SIZE	1126
static uint8_t g_ntc_table_data_buf[NTC_TABLE_DATA_BUF_SIZE];

/**
 * @brief Test storage write and read functionality
 * 
 * This function tests the storage system by:
 * 1. Writing test data directly
 * 2. Calculating CRC32
 * 3. Updating header
 * 4. Reading back and verifying
 */
static void test_storage_write_read(uint8_t table_id)
{
	int ret;
	printk("\r\n=== Testing Storage Write/Read for table %d ===\r\n", table_id);
	
	/* Prepare test data (simple pattern for verification) */
	uint8_t test_data[64];
	for (int i = 0; i < 64; i++) {
		test_data[i] = (uint8_t)(0xAA + i); /* Pattern: 0xAA, 0xAB, 0xAC, ... */
	}
	uint32_t test_data_len = sizeof(test_data);
	
	printk("Test data length: %u bytes\r\n", test_data_len);
	printk("First 16 bytes of test data: ");
	for (int i = 0; i < 16; i++) {
		printk("%02X ", test_data[i]);
	}
	printk("\r\n");
	
	/* Delete old file */
	printk("Deleting old file...\r\n");
	ret = storage_file_delete(table_id, test_data_len);
	if (ret != 0) {
		printk("Warning: Failed to delete old file, ret=%d\r\n", ret);
	}
	
	/* Write test data in chunks */
	printk("Writing test data...\r\n");
	uint32_t offset = 0;
	uint32_t chunk_size = 32; /* Write in 32-byte chunks */
	uint32_t crc32 = 0xFFFFFFFF; /* Initialize CRC32 */
	
	while (offset < test_data_len) {
		uint32_t current_chunk = (test_data_len - offset > chunk_size) ? chunk_size : (test_data_len - offset);
		ret = storage_file_write(table_id, offset, current_chunk, &test_data[offset]);
		if (ret != 0) {
			printk("Error: Failed to write data at offset %u, ret=%d\r\n", offset, ret);
			return;
		}
		/* Update CRC32 incrementally */
		crc32 = storage_update_crc32(crc32, &test_data[offset], current_chunk);
		printk("Written %u bytes at offset %u, CRC32=0x%08X\r\n", current_chunk, offset, crc32);
		offset += current_chunk;
	}
	
	/* Finalize CRC32 */
	uint32_t final_crc32 = ~crc32;
	printk("Final CRC32: 0x%08X\r\n", final_crc32);
	
	/* Update header */
	printk("Updating header...\r\n");
	ret = storage_file_update_header(table_id, test_data_len, final_crc32);
	if (ret != 0) {
		printk("Error: Failed to update header, ret=%d\r\n", ret);
		return;
	}
	printk("Header updated successfully\r\n");
	
	/* Read back and verify */
	printk("Reading back data...\r\n");
	ret = storage_file_read_data(table_id, g_ntc_table_data_buf, test_data_len);
	if (ret != 0) {
		printk("Error: Failed to read data, ret=%d\r\n", ret);
		return;
	}
	
	printk("Data read: %u bytes\r\n", test_data_len);
	printk("First 16 bytes of read data: ");
	for (uint32_t i = 0; i < 16; i++) {
		printk("%02X ", g_ntc_table_data_buf[i]);
	}
	printk("\r\n");
	
	/* Compare data */
	bool data_match = true;
	for (uint32_t i = 0; i < test_data_len; i++) {
		if (g_ntc_table_data_buf[i] != test_data[i]) {
			printk("Data mismatch at offset %u: expected 0x%02X, got 0x%02X\r\n",
			       i, test_data[i], g_ntc_table_data_buf[i]);
			data_match = false;
			if (i >= 16) break; /* Only print first few mismatches */
		}
	}
	
	if (data_match) {
		printk("Data comparison: PASSED\r\n");
	} else {
		printk("Data comparison: FAILED\r\n");
	}
	
	/* Calculate CRC32 of read data */
	uint32_t calculated_crc = storage_calculate_crc32(g_ntc_table_data_buf, test_data_len);
	printk("CRC32: stored=0x%08X, calculated=0x%08X\r\n", final_crc32, calculated_crc);
	
	if (calculated_crc == final_crc32) {
		printk("CRC32 verification: PASSED\r\n");
	} else {
		printk("CRC32 verification: FAILED\r\n");
	}
	
	/* Read header and validate */
	struct storage_file_header header;
	ret = storage_file_read_header(table_id, &header);
	if (ret != 0) {
		printk("Error: Failed to read header, ret=%d\r\n", ret);
		return;
	}
	
	printk("Header: magic=0x%08X, type=0x%02X, data_length=%u, crc32=0x%08X\r\n",
	       header.magic, header.file_type, header.data_length, header.crc32);
	
	ret = storage_file_validate(&header, g_ntc_table_data_buf, table_id);
	if (ret == 0) {
		printk("Full validation: PASSED\r\n");
	} else {
		printk("Full validation: FAILED, ret=%d\r\n", ret);
	}
	
	printk("=== Test completed ===\r\n\r\n");
}

/*
 * SPDX-License-Identifier: Apache-2.0
 */

 #include <hal_ch32fun.h>
 #include <zephyr/kernel.h>
 #include <zephyr/sys/util.h>
 
 void sys_arch_reboot(int type)
 {
	 ARG_UNUSED(type);
 
	 NVIC_SystemReset();
 
	 while (1) {
	 }
 }
 
static const char *key_event_str(enum key_event_type event)
{
	switch (event) {
	case KEY_EVENT_PRESS_DOWN:
		return "press_down";
	case KEY_EVENT_PRESS_UP:
		return "press_up";
	case KEY_EVENT_PRESS_REPEAT:
		return "press_repeat";
	case KEY_EVENT_SINGLE_CLICK:
		return "single_click";
	case KEY_EVENT_DOUBLE_CLICK:
		return "double_click";
	case KEY_EVENT_LONG_START:
		return "long_start";
	case KEY_EVENT_LONG_HOLD:
		return "long_hold";
	default:
		return "unknown";
	}
}

/**
 * @brief Load parameters from storage
 * 
 * Read parameter settings from storage and load into parameter array.
 * This function should be called after storage_init().
 * 
 * @return 0 on success, negative error code on failure
 */
static int load_parameters_from_storage(void)
{
	size_t actual_length = 0;
	int32_t *param_array = parameter_get_array();
	int ret = storage_file_read(STORAGE_FILE_ID_PARAMETER_SETTING,
				    (uint8_t *)param_array,
				    PARAM_TYPE_MAX * sizeof(int32_t),
				    &actual_length);
	if (ret == 0 && actual_length > 0) {
		printk("Parameters loaded from storage: %u bytes\r\n", (unsigned int)actual_length);
		/* Debug: Print first few parameter values */
		printk("Debug: First 4 params: %d, %d, %d, %d\r\n",
		       param_array[0], param_array[1], param_array[2], param_array[3]);
		/* Validate loaded parameters and set defaults for invalid ones */
		if (parameter_get_value(PARAM_TYPE_SYS_REF_VOLT) <= 0) {
			printk("Warning: sys_ref_volt is invalid, setting to default 2048 mV (2.048V)\r\n");
			parameter_set_value(PARAM_TYPE_SYS_REF_VOLT, 2048);
		}
		return 0;
	}
	if (ret != 0) {
		printk("Warning: Failed to load parameters from storage, ret=%d\r\n", ret);
		/* Set default values when loading fails */
		printk("Setting default parameter values\r\n");
		parameter_set_value(PARAM_TYPE_SYS_REF_VOLT, 2048); /* Default: 2.048V = 2048mV (MCP4728 reference voltage) */
		return ret;
	}
	printk("Warning: No parameters found in storage, using defaults\r\n");
	/* Set default values when no parameters found */
	parameter_set_value(PARAM_TYPE_SYS_REF_VOLT, 2048); /* Default: 2.048V = 2048mV (MCP4728 reference voltage) */
	return -1;
}

/**
 * @brief Read and validate NTC table
 * 
 * Read NTC table from storage and validate header and CRC32.
 * 
 * @param table_id NTC table ID (0-9)
 */
static void test_read_ntc_table(uint8_t table_id)
{
	int ret;
	struct storage_file_header header;
	
	printk("=== Reading NTC table %d ===\r\n", table_id);
	
	/* Validate table ID */
	if (table_id > 9) {
		printk("Error: Invalid table ID %d (must be 0-9)\r\n", table_id);
		return;
	}
	
	/* Read header */
	ret = storage_file_read_header(table_id, &header);
	if (ret != 0) {
		printk("Error: Failed to read header, ret=%d\r\n", ret);
		return;
	}
	
	/* Check if file exists */
	if (header.magic != STORAGE_FILE_MAGIC) {
		printk("NTC table %d not found (magic=0x%08X)\r\n", table_id, header.magic);
		return;
	}
	
	printk("Header: magic=0x%08X, type=0x%02X, data_length=%u, crc32=0x%08X\r\n",
	       header.magic, header.file_type, header.data_length, header.crc32);
	
	/* If no data, just validate header */
	if (header.data_length == 0) {
		ret = storage_file_validate(&header, NULL, table_id);
		if (ret == 0) {
			printk("NTC table %d validated successfully (empty file)\r\n", table_id);
		} else {
			printk("Error: NTC table %d validation failed, ret=%d\r\n", table_id, ret);
		}
		return;
	}
	
	/* Check if data length exceeds buffer size */
	if (header.data_length > NTC_TABLE_DATA_BUF_SIZE) {
		printk("Error: Data length %u exceeds buffer size %u\r\n",
		       header.data_length, NTC_TABLE_DATA_BUF_SIZE);
		return;
	}
	
	/* Read data without validation (we'll validate ourselves) */
	ret = storage_file_read_data(table_id, g_ntc_table_data_buf, header.data_length);
	if (ret != 0) {
		printk("Error: Failed to read data, ret=%d\r\n", ret);
		return;
	}
	
	printk("Data read: %u bytes\r\n", header.data_length);
	
	/* Print first few bytes of read data for debugging */
	uint32_t print_len = (header.data_length < 32) ? header.data_length : 32;
	printk("First %u bytes of read data: ", print_len);
	for (uint32_t i = 0; i < print_len; i++) {
		printk("%02X ", g_ntc_table_data_buf[i]);
	}
	printk("\r\n");
	
	/* Calculate CRC32 for debugging */
	uint32_t calculated_crc = storage_calculate_crc32(g_ntc_table_data_buf, header.data_length);
	printk("CRC32: stored=0x%08X, calculated=0x%08X\r\n", header.crc32, calculated_crc);
	
	/* Validate header and CRC32 */
	ret = storage_file_validate(&header, g_ntc_table_data_buf, table_id);
	if (ret == 0) {
		printk("NTC table %d validated successfully\r\n", table_id);
		/* Print first few bytes of data for debugging */
		uint32_t print_len = (header.data_length < 32) ? header.data_length : 32;
		printk("First %u bytes: ", print_len);
		for (uint32_t i = 0; i < print_len; i++) {
			printk("%02X ", g_ntc_table_data_buf[i]);
		}
		printk("\r\n");
	} else {
		printk("Error: NTC table %d validation failed, ret=%d (STORAGE_ERR_CHECKSUM=%d)\r\n",
		       table_id, ret, STORAGE_ERR_CHECKSUM);
		if (ret == STORAGE_ERR_CHECKSUM) {
			printk("CRC32 mismatch: stored=0x%08X, calculated=0x%08X\r\n",
			       header.crc32, calculated_crc);
		}
	}
}

int main(void)
{
	if (!device_is_ready(clk)) {
		printk("Clock device not ready\r\n");
		return -1;
	}

	if (!device_is_ready(i2c_dev)) {
		printk("I2C device not ready\r\n");
		return -1;
	}

	#if TIMER_CNT_ENABLED
	if (tmr_cnt_init() != 0) {
		printk("Timer counter init failed\r\n");
		return -1;
	}
	#endif

	key_init();
	encoder_init();
	encoder_start(50);  /* Start periodic encoder reading with 50ms period */

	/* Initialize UART protocol module */		
	int ret = uart_protocol_init(NULL);
	if (ret != 0) {
		printk("UART protocol init failed, error code: %d\r\n", ret);
		return -1;
	}

	/* Initialize state machine task */
	if (statemachine_task_init() != 0) {
		printk("StateMachine task init failed\r\n");
		return -1;
	}

	storage_init();
	/* Load parameters from storage */
	load_parameters_from_storage(); /* Function now handles defaults internally */
	/* Print some key parameters for debugging */
	int32_t sys_ref_volt = parameter_get_value(PARAM_TYPE_SYS_REF_VOLT);
	int32_t ch0_temp = parameter_get_value(PARAM_TYPE_CH0_TEMP);
	int32_t ch0_ref_volt = parameter_get_value(PARAM_TYPE_CH0_REF_VOLT);
	int32_t ch0_res = parameter_get_value(PARAM_TYPE_CH0_RES);
	int32_t ch0_ntc_idx = parameter_get_value(PARAM_TYPE_CH0_NTC_IDX);
	printk("Debug: sys_ref_volt=%d mV, ch0: temp=%d (0.1°C), ref_volt=%d mV, res=%d Ω, ntc_idx=%d\r\n",
	       sys_ref_volt, ch0_temp, ch0_ref_volt, ch0_res, ch0_ntc_idx);
	/* Initialize NTC table manager and load tables for all channels */
	if (ntc_table_manager_init() != 0) {
		printk("Warning: NTC table manager init failed\r\n");
	}
	
	/* Initialize MCP4728 control task */
	if (mcp4728_task_init() != 0) {
		printk("MCP4728 task init failed\r\n");
		return -1;
	}
	
	/* Wait a bit for task to be ready */
	k_sleep(K_MSEC(100));
	
	/* Publish update message to initialize DAC output from parameters */
	/* Update all 4 channels (MCP4728 has 4 channels: A, B, C, D) */
	struct mcp4728_update_msg update_msg = {
		.type = MCP4728_UPDATE_FROM_PARAM,
		.data.channel_mask = 0x0F  /* Update all 4 channels: bit 0-3 */
	};
	ret = zbus_chan_pub(&mcp4728_update_chan, &update_msg, K_MSEC(500));
	if (ret != 0) {
		printk("Warning: Failed to publish MCP4728 update message on startup, ret=%d\r\n", ret);
	} else {
		printk("MCP4728 update message published on startup (all 4 channels)\r\n");
	}

	lcd_init();
	lcd_fill_rectangle(0, 0, 159, 79, RGB888_TO_RGB565(255, 0, 0));		
	while (1) {
		#if USE_HORIZONTAL == 0 || USE_HORIZONTAL == 1
		// 绘制一个红色矩形，从(10, 20)到(50, 60)
		lcd_fill_rectangle(10, 20, 50, 60, RGB888_TO_RGB565(255, 0, 0));
		k_sleep(K_MSEC(300));
		// 绘制一个绿色矩形，从(0, 0)到(79, 159) - 相当于清屏
		lcd_fill_rectangle(0, 0, 79, 159, RGB888_TO_RGB565(0, 255, 0));
		k_sleep(K_MSEC(300));
		// 绘制一个蓝色小方块
		lcd_fill_rectangle(30, 70, 50, 90, RGB888_TO_RGB565(0, 0, 255));
		k_sleep(K_MSEC(300));
		// 绘制多个矩形创建图案
		lcd_clear(RGB888_TO_RGB565(0, 0, 0));  // 先清屏为黑色
		k_sleep(K_MSEC(300));
		lcd_fill_rectangle(10, 10, 30, 30, RGB888_TO_RGB565(255, 0, 0));    // 红色方块
		k_sleep(K_MSEC(300));
		lcd_fill_rectangle(50, 10, 70, 30, RGB888_TO_RGB565(0, 255, 0));    // 绿色方块
		k_sleep(K_MSEC(300));
		lcd_fill_rectangle(10, 50, 30, 70, RGB888_TO_RGB565(0, 0, 255));    // 蓝色方块
		k_sleep(K_MSEC(300));
		lcd_fill_rectangle(50, 50, 70, 70, RGB888_TO_RGB565(255, 255, 0));  // 黄色方块	
		k_sleep(K_MSEC(300));

		lcd_clear(RGB888_TO_RGB565(0, 0, 0));
		k_sleep(K_MSEC(300));
		#else
		lcd_fill_rectangle(0, 0, 159, 79, RGB888_TO_RGB565(255, 0, 0));
		k_sleep(K_MSEC(300));
		lcd_fill_rectangle(0, 0, 159, 79, RGB888_TO_RGB565(0, 255, 0));
		k_sleep(K_MSEC(300));
		lcd_fill_rectangle(0, 0, 159, 79, RGB888_TO_RGB565(0, 0, 255));
		k_sleep(K_MSEC(300));
		lcd_fill_rectangle(0, 0, 159, 79, RGB888_TO_RGB565(255, 255, 0));
		// printk("Hello, World!\r\n");
		k_sleep(K_MSEC(500));
		#endif
		#if 0
		lcd_clear(RGB888_TO_RGB565(255, 0, 0));
		k_sleep(K_MSEC(1000));
		lcd_clear(RGB888_TO_RGB565(0, 255, 0));
		k_sleep(K_MSEC(1000));
		lcd_clear(RGB888_TO_RGB565(0, 0, 255));
		k_sleep(K_MSEC(1000));
		lcd_clear(RGB888_TO_RGB565(255, 255, 0));
		k_sleep(K_MSEC(1000));
		lcd_clear(RGB888_TO_RGB565(0, 255, 255));
		k_sleep(K_MSEC(1000));
		lcd_clear(RGB888_TO_RGB565(255, 0, 255));
		k_sleep(K_MSEC(1000));
		lcd_clear(RGB888_TO_RGB565(255, 255, 255));
		k_sleep(K_MSEC(1000));
		#endif
	}
	return 0;
}

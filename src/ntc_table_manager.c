/**
 * @file ntc_table_manager.c
 * @brief NTC table management implementation for multiple channels
 */

#include "ntc_table_manager.h"
#include "ntc_storage.h"
#include "parameter.h"
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/byteorder.h>

/* Global static buffers for NTC table data (one per channel) */
static uint8_t g_ntc_table_buf[NTC_CHANNEL_COUNT][NTC_TABLE_DATA_BUF_SIZE];

/* Track which NTC table is loaded for each channel (0xFF = not loaded) */
static uint8_t g_ntc_table_loaded[NTC_CHANNEL_COUNT] = {
	NTC_TABLE_INVALID_IDX,
	NTC_TABLE_INVALID_IDX,
	NTC_TABLE_INVALID_IDX,
	NTC_TABLE_INVALID_IDX
};

/* Store header for each channel */
static struct storage_file_header g_ntc_table_header[NTC_CHANNEL_COUNT];

/**
 * @brief Load NTC table for a specific channel
 * 
 * @param channel Channel number (0-3)
 * @return 0 on success, negative error code on failure
 */
static int load_ntc_table_for_channel(uint8_t channel)
{
	int ret;
	struct storage_file_header header;
	uint8_t ntc_idx;
	if (channel >= NTC_CHANNEL_COUNT) {
		return STORAGE_ERR_INVALID;
	}
	/* Get NTC table index for this channel */
	ntc_idx = (uint8_t)parameter_get_value(PARAM_TYPE_CH0_NTC_IDX + channel);
	/* Check if already loaded */
	if (g_ntc_table_loaded[channel] == ntc_idx && ntc_idx != NTC_TABLE_INVALID_IDX) {
		return STORAGE_OK;
	}
	/* Validate NTC table index */
	if (ntc_idx > 9) {
		printk("Channel %d: Invalid NTC table index %d\r\n", channel, ntc_idx);
		g_ntc_table_loaded[channel] = NTC_TABLE_INVALID_IDX;
		return STORAGE_ERR_INVALID;
	}
	/* Read header */
	ret = storage_file_read_header(ntc_idx, &header);
	if (ret != 0) {
		printk("Channel %d: Failed to read NTC table %d header, ret=%d\r\n",
		       channel, ntc_idx, ret);
		g_ntc_table_loaded[channel] = NTC_TABLE_INVALID_IDX;
		return ret;
	}
	/* Check if file exists */
	if (header.magic != STORAGE_FILE_MAGIC) {
		printk("Channel %d: NTC table %d not found\r\n", channel, ntc_idx);
		g_ntc_table_loaded[channel] = NTC_TABLE_INVALID_IDX;
		return STORAGE_ERR_NOT_FOUND;
	}
	/* Check if data length exceeds buffer size */
	if (header.data_length > NTC_TABLE_DATA_BUF_SIZE) {
		printk("Channel %d: NTC table %d too large (%u > %u)\r\n",
		       channel, ntc_idx, header.data_length, NTC_TABLE_DATA_BUF_SIZE);
		g_ntc_table_loaded[channel] = NTC_TABLE_INVALID_IDX;
		return STORAGE_ERR_RANGE;
	}
	/* Read data */
	if (header.data_length > 0) {
		ret = storage_file_read_data(ntc_idx, g_ntc_table_buf[channel],
					     header.data_length);
		if (ret != 0) {
			printk("Channel %d: Failed to read NTC table %d data, ret=%d\r\n",
			       channel, ntc_idx, ret);
			g_ntc_table_loaded[channel] = NTC_TABLE_INVALID_IDX;
			return ret;
		}
		/* Validate CRC32 */
		ret = storage_file_validate(&header, g_ntc_table_buf[channel], ntc_idx);
		if (ret != 0) {
			printk("Channel %d: NTC table %d validation failed, ret=%d\r\n",
			       channel, ntc_idx, ret);
			g_ntc_table_loaded[channel] = NTC_TABLE_INVALID_IDX;
			return ret;
		}
		/* Validate BIN file format according to CSV转BIN文件规则.md */
		if (header.data_length < 18) {
			printk("Channel %d: NTC table %d data too short (%u < 18 bytes)\r\n",
			       channel, ntc_idx, header.data_length);
			g_ntc_table_loaded[channel] = NTC_TABLE_INVALID_IDX;
			return STORAGE_ERR_RANGE;
		}
		/* Check magic_code (0xAA55) at offset 0x00 */
		uint16_t magic = sys_get_le16(&g_ntc_table_buf[channel][0]);
		if (magic != 0xAA55) {
			printk("Channel %d: NTC table %d invalid magic code (0x%04X != 0xAA55)\r\n",
			       channel, ntc_idx, magic);
			g_ntc_table_loaded[channel] = NTC_TABLE_INVALID_IDX;
			return STORAGE_ERR_INVALID;
		}
		/* Read start_temp (int16_t) at offset 0x0E (14) */
		int16_t start_temp = (int16_t)sys_get_le16(&g_ntc_table_buf[channel][14]);
		/* Read step_sum (int16_t) at offset 0x10 (16) */
		int16_t step_sum = (int16_t)sys_get_le16(&g_ntc_table_buf[channel][16]);
		/* Validate step_sum range */
		if (step_sum <= 0 || step_sum > 32767) {
			printk("Channel %d: NTC table %d invalid step_sum (%d)\r\n",
			       channel, ntc_idx, step_sum);
			g_ntc_table_loaded[channel] = NTC_TABLE_INVALID_IDX;
			return STORAGE_ERR_RANGE;
		}
		/* Validate data length: should be 18 + 4 * step_sum */
		uint32_t expected_length = 18 + (4 * (uint32_t)step_sum);
		if (header.data_length < expected_length) {
			printk("Channel %d: NTC table %d data length mismatch (%u < %u)\r\n",
			       channel, ntc_idx, header.data_length, expected_length);
			g_ntc_table_loaded[channel] = NTC_TABLE_INVALID_IDX;
			return STORAGE_ERR_RANGE;
		}
		printk("Channel %d: NTC table %d format validated (start_temp=%d, step_sum=%d)\r\n",
		       channel, ntc_idx, start_temp, step_sum);
	}
	/* Store header and mark as loaded */
	g_ntc_table_header[channel] = header;
	g_ntc_table_loaded[channel] = ntc_idx;
	printk("Channel %d: NTC table %d loaded successfully (%u bytes)\r\n",
	       channel, ntc_idx, header.data_length);
	return STORAGE_OK;
}

int ntc_table_manager_init(void)
{
	int ret;
	int failed_count = 0;
	printk("Loading NTC tables for all channels...\r\n");
	for (uint8_t ch = 0; ch < NTC_CHANNEL_COUNT; ch++) {
		ret = load_ntc_table_for_channel(ch);
		if (ret != 0) {
			failed_count++;
			printk("Warning: Failed to load NTC table for channel %d\r\n", ch);
		}
	}
	if (failed_count > 0) {
		printk("Warning: %d channel(s) failed to load NTC table\r\n", failed_count);
		return -1;
	}
	printk("All NTC tables loaded successfully\r\n");
	return 0;
}

int ntc_table_load_for_channel(uint8_t channel)
{
	return load_ntc_table_for_channel(channel);
}

int ntc_table_reload_for_channel(uint8_t channel)
{
	if (channel >= NTC_CHANNEL_COUNT) {
		return STORAGE_ERR_INVALID;
	}
	/* Force reload by clearing loaded flag */
	g_ntc_table_loaded[channel] = NTC_TABLE_INVALID_IDX;
	return load_ntc_table_for_channel(channel);
}

const uint8_t *ntc_table_get_data(uint8_t channel)
{
	if (channel >= NTC_CHANNEL_COUNT) {
		return NULL;
	}
	if (g_ntc_table_loaded[channel] == NTC_TABLE_INVALID_IDX) {
		return NULL;
	}
	return g_ntc_table_buf[channel];
}

uint8_t ntc_table_get_loaded_index(uint8_t channel)
{
	if (channel >= NTC_CHANNEL_COUNT) {
		return NTC_TABLE_INVALID_IDX;
	}
	return g_ntc_table_loaded[channel];
}

bool ntc_table_is_loaded(uint8_t channel)
{
	if (channel >= NTC_CHANNEL_COUNT) {
		return false;
	}
	return (g_ntc_table_loaded[channel] != NTC_TABLE_INVALID_IDX);
}

int ntc_table_get_header(uint8_t channel, struct storage_file_header *header)
{
	if (channel >= NTC_CHANNEL_COUNT) {
		return STORAGE_ERR_INVALID;
	}
	if (g_ntc_table_loaded[channel] == NTC_TABLE_INVALID_IDX) {
		return STORAGE_ERR_NOT_FOUND;
	}
	if (header != NULL) {
		*header = g_ntc_table_header[channel];
	}
	return STORAGE_OK;
}

int ntc_table_reload_by_table_id(uint8_t table_id)
{
	int reloaded_count = 0;
	if (table_id > 9) {
		return STORAGE_ERR_INVALID;
	}
	printk("Reloading NTC table %d for all channels using it...\r\n", table_id);
	for (uint8_t ch = 0; ch < NTC_CHANNEL_COUNT; ch++) {
		uint8_t channel_ntc_idx = (uint8_t)parameter_get_value(PARAM_TYPE_CH0_NTC_IDX + ch);
		if (channel_ntc_idx == table_id) {
			int ret = ntc_table_reload_for_channel(ch);
			if (ret == 0) {
				reloaded_count++;
				printk("Channel %d: NTC table %d reloaded successfully\r\n", ch, table_id);
			} else {
				printk("Warning: Channel %d failed to reload NTC table %d, ret=%d\r\n",
				       ch, table_id, ret);
			}
		}
	}
	if (reloaded_count == 0) {
		printk("No channels are currently using NTC table %d\r\n", table_id);
	} else {
		printk("NTC table %d reloaded for %d channel(s)\r\n", table_id, reloaded_count);
	}
	return reloaded_count;
}


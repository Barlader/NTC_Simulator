/*
 * NTC Storage Module
 * 
 * This module handles storage of system configuration, channel configurations,
 * and NTC tables in flash memory.
 */

#include "ntc_storage.h"
#include <zephyr/drivers/flash.h>
#include <zephyr/storage/flash_map.h>
#include <zephyr/sys/util.h>
#include <zephyr/sys/printk.h>
#include <zephyr/kernel.h>
#include <string.h>

/* Flash device - will be configured via devicetree or manual initialization */
static const struct device *flash_dev;

/* Calculate addresses for each region */
#define CHANNEL_ADDR(ch) \
	(NTC_STORAGE_CHANNEL_BASE + (ch) * NTC_STORAGE_CHANNEL_SIZE)

#define NTC_TABLE_ADDR(idx) \
	(NTC_STORAGE_NTC_TABLE_BASE + (idx) * NTC_STORAGE_NTC_TABLE_SIZE)

/**
 * @brief Calculate CRC32 checksum
 * 
 * Simple CRC32 implementation for data validation.
 * This is a placeholder - replace with proper CRC32 if available.
 */
static uint32_t calculate_crc32(const uint8_t *data, size_t len)
{
	uint32_t crc = 0xFFFFFFFF;
	uint32_t polynomial = 0xEDB88320;
	
	for (size_t i = 0; i < len; i++) {
		crc ^= data[i];
		for (int j = 0; j < 8; j++) {
			if (crc & 1) {
				crc = (crc >> 1) ^ polynomial;
			} else {
				crc >>= 1;
			}
		}
	}
	
	return ~crc;
}

/**
 * @brief Read data from flash
 */
static int flash_read_data(off_t offset, void *data, size_t len)
{
	if (flash_dev == NULL) {
		return NTC_STORAGE_ERR_IO;
	}

	int ret = flash_read(flash_dev, offset, data, len);
	if (ret != 0) {
		return NTC_STORAGE_ERR_IO;
	}

	return NTC_STORAGE_OK;
}

/**
 * @brief Write data to flash (with erase if needed)
 */
static int flash_write_data(off_t offset, const void *data, size_t len)
{
	if (flash_dev == NULL) {
		return NTC_STORAGE_ERR_IO;
	}

	/* Check if sector needs to be erased */
	uint8_t *read_buf = k_malloc(len);
	if (read_buf == NULL) {
		return NTC_STORAGE_ERR_IO;
	}

	int ret = flash_read(flash_dev, offset, read_buf, len);
	if (ret != 0) {
		k_free(read_buf);
		return NTC_STORAGE_ERR_IO;
	}

	/* Check if sector is already erased (all 0xFF) */
	bool needs_erase = false;
	for (size_t i = 0; i < len; i++) {
		if (read_buf[i] != 0xFF) {
			needs_erase = true;
			break;
		}
	}
	k_free(read_buf);

	/* Erase sector if needed */
	if (needs_erase) {
		/* Align offset to sector boundary */
		off_t sector_offset = offset & ~(NTC_STORAGE_SECTOR_SIZE - 1);
		ret = flash_erase(flash_dev, sector_offset, NTC_STORAGE_SECTOR_SIZE);
		if (ret != 0) {
			return NTC_STORAGE_ERR_IO;
		}
	}

	/* Write data */
	ret = flash_write(flash_dev, offset, data, len);
	if (ret != 0) {
		return NTC_STORAGE_ERR_IO;
	}

	return NTC_STORAGE_OK;
}

/**
 * @brief Validate NTC table structure
 * 
 * NTC table structure:
 * - uint32_t magic_num (at offset 0)
 * - uint32_t crc32 (at offset 4)
 * - struct ntc_table_header (at offset 8)
 * - uint32_t resistance_table[data_length]
 * - char manufacturer[12]
 * - uint32_t part_number
 */
static int validate_ntc_table(const uint8_t *data, size_t size,
			      struct ntc_table_header *header)
{
	if (data == NULL || header == NULL) {
		return NTC_STORAGE_ERR_INVALID;
	}

	/* Check minimum size: magic_num + CRC32 + header */
	if (size < sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct ntc_table_header)) {
		return NTC_STORAGE_ERR_INVALID;
	}

	/* Verify magic number */
	uint32_t magic;
	memcpy(&magic, data, sizeof(uint32_t));
	if (magic != NTC_MAGIC_NTC_TABLE) {
		return NTC_STORAGE_ERR_INVALID;
	}

	/* Read header (skip magic_num + CRC32) */
	memcpy(header, data + sizeof(uint32_t) + sizeof(uint32_t),
	       sizeof(struct ntc_table_header));

	/* Validate header fields */
	if (header->data_length == 0 || header->data_length > NTC_TABLE_MAX_ENTRIES) {
		return NTC_STORAGE_ERR_INVALID;
	}

	if (header->temp_step == 0) {
		return NTC_STORAGE_ERR_INVALID;
	}

	/* Calculate expected size: magic_num + CRC32 + header + resistance_table + manufacturer + part_number */
	size_t expected_size = sizeof(uint32_t) +  /* magic_num */
			      sizeof(uint32_t) +  /* CRC32 */
			      sizeof(struct ntc_table_header) +
			      (header->data_length * sizeof(uint32_t)) +
			      NTC_MANUFACTURER_NAME_LEN +
			      sizeof(uint32_t);

	if (size < expected_size) {
		return NTC_STORAGE_ERR_INVALID;
	}

	/* Verify CRC32 */
	uint32_t stored_crc;
	memcpy(&stored_crc, data + sizeof(uint32_t), sizeof(uint32_t));

	/* Calculate CRC32 over all data except magic_num and CRC32 fields */
	uint32_t calculated_crc = calculate_crc32(data + sizeof(uint32_t) + sizeof(uint32_t),
						  size - sizeof(uint32_t) - sizeof(uint32_t));

	if (calculated_crc != stored_crc) {
		return NTC_STORAGE_ERR_CHECKSUM;
	}

	return NTC_STORAGE_OK;
}

int ntc_storage_set_flash_device(const struct device *dev)
{
	if (dev == NULL) {
		return NTC_STORAGE_ERR_INVALID;
	}

	if (!device_is_ready(dev)) {
		return NTC_STORAGE_ERR_IO;
	}

	flash_dev = dev;
	return NTC_STORAGE_OK;
}

int ntc_storage_init(void)
{
	/* Validate flash device is set */
	if (flash_dev == NULL) {
		printk("NTC Storage: Flash device not set. Call ntc_storage_set_flash_device() first.\n");
		return NTC_STORAGE_ERR_IO;
	}

	if (!device_is_ready(flash_dev)) {
		printk("NTC Storage: Flash device not ready\n");
		return NTC_STORAGE_ERR_IO;
	}

	return NTC_STORAGE_OK;
}

int ntc_storage_read_system_config(struct ntc_system_config *config)
{
	if (config == NULL) {
		return NTC_STORAGE_ERR_INVALID;
	}

	int ret = flash_read_data(NTC_STORAGE_CONFIG_BASE, config,
				  sizeof(struct ntc_system_config));
	if (ret != NTC_STORAGE_OK) {
		return ret;
	}

	/* Verify magic number */
	if (config->magic_num != NTC_MAGIC_SYSTEM_CONFIG) {
		return NTC_STORAGE_ERR_INVALID;
	}

	/* Verify CRC32 (calculate over all data except magic_num and CRC32 fields) */
	uint32_t stored_crc = config->crc32;
	uint32_t calculated_crc = calculate_crc32((const uint8_t *)config +
						  sizeof(uint32_t) + sizeof(uint32_t),
						  sizeof(struct ntc_system_config) -
						  sizeof(uint32_t) - sizeof(uint32_t));

	if (calculated_crc != stored_crc) {
		return NTC_STORAGE_ERR_CHECKSUM;
	}

	return NTC_STORAGE_OK;
}

int ntc_storage_write_system_config(const struct ntc_system_config *config)
{
	if (config == NULL) {
		return NTC_STORAGE_ERR_INVALID;
	}

	/* Validate backlight brightness */
	if (config->backlight_brightness > 255) {
		return NTC_STORAGE_ERR_RANGE;
	}

	/* Prepare config with magic number and CRC32 */
	struct ntc_system_config config_with_crc;
	memcpy(&config_with_crc, config, sizeof(struct ntc_system_config));
	
	/* Set magic number */
	config_with_crc.magic_num = NTC_MAGIC_SYSTEM_CONFIG;
	
	/* Calculate and set CRC32 (calculate over all data except magic_num and CRC32 fields) */
	config_with_crc.crc32 = 0;
	config_with_crc.crc32 = calculate_crc32((const uint8_t *)&config_with_crc +
						sizeof(uint32_t) + sizeof(uint32_t),
						sizeof(struct ntc_system_config) -
						sizeof(uint32_t) - sizeof(uint32_t));

	return flash_write_data(NTC_STORAGE_CONFIG_BASE, &config_with_crc,
			       sizeof(struct ntc_system_config));
}

int ntc_storage_read_channel_config(uint8_t channel,
				    struct ntc_channel_config *config)
{
	if (config == NULL) {
		return NTC_STORAGE_ERR_INVALID;
	}

	if (channel >= NTC_CHANNEL_COUNT) {
		return NTC_STORAGE_ERR_RANGE;
	}

	int ret = flash_read_data(CHANNEL_ADDR(channel), config,
				  sizeof(struct ntc_channel_config));
	if (ret != NTC_STORAGE_OK) {
		return ret;
	}

	/* Verify magic number */
	if (config->magic_num != NTC_MAGIC_CHANNEL_CONFIG) {
		return NTC_STORAGE_ERR_INVALID;
	}

	/* Verify CRC32 (calculate over all data except magic_num and CRC32 fields) */
	uint32_t stored_crc = config->crc32;
	uint32_t calculated_crc = calculate_crc32((const uint8_t *)config +
						  sizeof(uint32_t) + sizeof(uint32_t),
						  sizeof(struct ntc_channel_config) -
						  sizeof(uint32_t) - sizeof(uint32_t));

	if (calculated_crc != stored_crc) {
		return NTC_STORAGE_ERR_CHECKSUM;
	}

	return NTC_STORAGE_OK;
}

int ntc_storage_write_channel_config(uint8_t channel,
				     const struct ntc_channel_config *config)
{
	if (config == NULL) {
		return NTC_STORAGE_ERR_INVALID;
	}

	if (channel >= NTC_CHANNEL_COUNT) {
		return NTC_STORAGE_ERR_RANGE;
	}

	/* Validate NTC table index */
	if (config->ntc_table_index != NTC_TABLE_INDEX_INVALID &&
	    config->ntc_table_index >= NTC_TABLE_MAX_COUNT) {
		return NTC_STORAGE_ERR_RANGE;
	}

	/* Prepare config with magic number and CRC32 */
	struct ntc_channel_config config_with_crc;
	memcpy(&config_with_crc, config, sizeof(struct ntc_channel_config));
	
	/* Set magic number */
	config_with_crc.magic_num = NTC_MAGIC_CHANNEL_CONFIG;
	
	/* Calculate and set CRC32 (calculate over all data except magic_num and CRC32 fields) */
	config_with_crc.crc32 = 0;
	config_with_crc.crc32 = calculate_crc32((const uint8_t *)&config_with_crc +
						sizeof(uint32_t) + sizeof(uint32_t),
						sizeof(struct ntc_channel_config) -
						sizeof(uint32_t) - sizeof(uint32_t));

	return flash_write_data(CHANNEL_ADDR(channel), &config_with_crc,
			       sizeof(struct ntc_channel_config));
}

int ntc_storage_load_table(const uint8_t *data, size_t size,
			   uint8_t *table_index)
{
	if (data == NULL || table_index == NULL) {
		return NTC_STORAGE_ERR_INVALID;
	}

	if (size > NTC_STORAGE_NTC_TABLE_SIZE) {
		return NTC_STORAGE_ERR_INVALID;
	}

	/* Validate table structure */
	struct ntc_table_header header;
	int ret = validate_ntc_table(data, size, &header);
	if (ret != NTC_STORAGE_OK) {
		return ret;
	}

	/* Find first available slot or use slot 0 if all are used */
	uint8_t slot = NTC_TABLE_MAX_COUNT;
	for (uint8_t i = 0; i < NTC_TABLE_MAX_COUNT; i++) {
		bool exists;
		ret = ntc_storage_table_exists(i, &exists);
		if (ret != NTC_STORAGE_OK) {
			continue;
		}
		if (!exists) {
			slot = i;
			break;
		}
	}

	/* If all slots are used, use slot 0 (overwrite) */
	if (slot == NTC_TABLE_MAX_COUNT) {
		slot = 0;
	}

	/* Write table to flash */
	ret = flash_write_data(NTC_TABLE_ADDR(slot), data, size);
	if (ret != NTC_STORAGE_OK) {
		return ret;
	}

	*table_index = slot;
	return NTC_STORAGE_OK;
}

int ntc_storage_get_table_info(uint8_t table_index,
			       struct ntc_table_info *info)
{
	if (info == NULL) {
		return NTC_STORAGE_ERR_INVALID;
	}

	if (table_index >= NTC_TABLE_MAX_COUNT) {
		return NTC_STORAGE_ERR_RANGE;
	}

	/* Check if table exists (all 0xFF means erased/empty) */
	uint8_t check_byte;
	int ret = flash_read_data(NTC_TABLE_ADDR(table_index), &check_byte, 1);
	if (ret != NTC_STORAGE_OK) {
		return ret;
	}

	if (check_byte == 0xFF) {
		return NTC_STORAGE_ERR_NOT_FOUND;
	}

	/* Verify magic number */
	uint32_t magic;
	ret = flash_read_data(NTC_TABLE_ADDR(table_index), &magic, sizeof(uint32_t));
	if (ret != NTC_STORAGE_OK) {
		return ret;
	}

	if (magic != NTC_MAGIC_NTC_TABLE) {
		return NTC_STORAGE_ERR_INVALID;
	}

	/* Read table header (skip magic_num + CRC32) */
	struct ntc_table_header header;
	ret = flash_read_data(NTC_TABLE_ADDR(table_index) + sizeof(uint32_t) + sizeof(uint32_t),
			     &header, sizeof(struct ntc_table_header));
	if (ret != NTC_STORAGE_OK) {
		return ret;
	}

	/* Validate header fields */
	if (header.data_length == 0 || header.data_length > NTC_TABLE_MAX_ENTRIES) {
		return NTC_STORAGE_ERR_INVALID;
	}

	if (header.temp_step == 0) {
		return NTC_STORAGE_ERR_INVALID;
	}

	/* Read entire table for CRC32 verification */
	size_t table_size = sizeof(uint32_t) +  /* magic_num */
			   sizeof(uint32_t) +  /* CRC32 */
			   sizeof(struct ntc_table_header) +
			   (header.data_length * sizeof(uint32_t)) +
			   NTC_MANUFACTURER_NAME_LEN +
			   sizeof(uint32_t);

	if (table_size > NTC_STORAGE_NTC_TABLE_SIZE) {
		return NTC_STORAGE_ERR_INVALID;
	}

	uint8_t *table_buf = k_malloc(table_size);
	if (table_buf == NULL) {
		return NTC_STORAGE_ERR_IO;
	}

	ret = flash_read_data(NTC_TABLE_ADDR(table_index), table_buf, table_size);
	if (ret != NTC_STORAGE_OK) {
		k_free(table_buf);
		return ret;
	}

	/* Validate table structure and CRC32 */
	struct ntc_table_header validate_header;
	ret = validate_ntc_table(table_buf, table_size, &validate_header);
	if (ret != NTC_STORAGE_OK) {
		k_free(table_buf);
		return ret;
	}

	/* Copy header info */
	info->temp_min = header.temp_min;
	info->temp_step = header.temp_step;
	info->data_length = header.data_length;

	/* Read manufacturer name and part number */
	off_t name_offset = sizeof(uint32_t) +  /* magic_num */
			   sizeof(uint32_t) +  /* CRC32 */
			   sizeof(struct ntc_table_header) +
			   (header.data_length * sizeof(uint32_t));

	memcpy(info->manufacturer, table_buf + name_offset, NTC_MANUFACTURER_NAME_LEN);
	memcpy(&info->part_number, table_buf + name_offset + NTC_MANUFACTURER_NAME_LEN,
	       sizeof(uint32_t));

	/* Ensure null termination */
	info->manufacturer[NTC_MANUFACTURER_NAME_LEN - 1] = '\0';

	k_free(table_buf);
	return NTC_STORAGE_OK;
}

int ntc_storage_get_resistance(uint8_t table_index, int16_t temperature,
			       uint32_t *resistance)
{
	if (resistance == NULL) {
		return NTC_STORAGE_ERR_INVALID;
	}

	if (table_index >= NTC_TABLE_MAX_COUNT) {
		return NTC_STORAGE_ERR_RANGE;
	}

	/* Check if table exists */
	uint8_t check_byte;
	int ret = flash_read_data(NTC_TABLE_ADDR(table_index), &check_byte, 1);
	if (ret != NTC_STORAGE_OK) {
		return ret;
	}

	if (check_byte == 0xFF) {
		return NTC_STORAGE_ERR_NOT_FOUND;
	}

	/* Verify magic number */
	uint32_t magic;
	ret = flash_read_data(NTC_TABLE_ADDR(table_index), &magic, sizeof(uint32_t));
	if (ret != NTC_STORAGE_OK) {
		return ret;
	}

	if (magic != NTC_MAGIC_NTC_TABLE) {
		return NTC_STORAGE_ERR_INVALID;
	}

	/* Read table header (skip magic_num + CRC32) */
	struct ntc_table_header header;
	ret = flash_read_data(NTC_TABLE_ADDR(table_index) + sizeof(uint32_t) + sizeof(uint32_t),
			     &header, sizeof(struct ntc_table_header));
	if (ret != NTC_STORAGE_OK) {
		return ret;
	}

	/* Validate header fields */
	if (header.data_length == 0 || header.data_length > NTC_TABLE_MAX_ENTRIES) {
		return NTC_STORAGE_ERR_INVALID;
	}

	if (header.temp_step == 0) {
		return NTC_STORAGE_ERR_INVALID;
	}

	/* Calculate temperature range */
	int16_t temp_max = header.temp_min +
			  (int16_t)(header.data_length - 1) * header.temp_step;

	/* Check if temperature is within range */
	if (temperature < header.temp_min || temperature > temp_max) {
		return NTC_STORAGE_ERR_RANGE;
	}

	/* Calculate index in table */
	int16_t temp_diff = temperature - header.temp_min;
	uint16_t index = temp_diff / header.temp_step;
	
	/* Handle boundary case */
	if (index >= header.data_length) {
		index = header.data_length - 1;
	}

	/* Read resistance value (skip magic_num + CRC32 + header) */
	off_t resistance_offset = NTC_TABLE_ADDR(table_index) +
				 sizeof(uint32_t) +  /* magic_num */
				 sizeof(uint32_t) +  /* CRC32 */
				 sizeof(struct ntc_table_header) +
				 (index * sizeof(uint32_t));

	ret = flash_read_data(resistance_offset, resistance, sizeof(uint32_t));
	if (ret != NTC_STORAGE_OK) {
		return ret;
	}

	/* Linear interpolation if needed */
	if (index < header.data_length - 1) {
		int16_t temp_at_index = header.temp_min + index * header.temp_step;
		int16_t temp_next = temp_at_index + header.temp_step;
		
		if (temperature > temp_at_index && temperature < temp_next) {
			uint32_t resistance_next;
			off_t next_offset = resistance_offset + sizeof(uint32_t);
			ret = flash_read_data(next_offset, &resistance_next,
					     sizeof(uint32_t));
			if (ret == NTC_STORAGE_OK) {
				/* Linear interpolation */
				int16_t temp_diff_curr = temperature - temp_at_index;
				int16_t temp_diff_total = temp_next - temp_at_index;
				
				if (resistance_next > *resistance) {
					uint32_t resistance_diff = resistance_next - *resistance;
					*resistance += (resistance_diff * temp_diff_curr) / temp_diff_total;
				} else {
					uint32_t resistance_diff = *resistance - resistance_next;
					*resistance -= (resistance_diff * temp_diff_curr) / temp_diff_total;
				}
			}
		}
	}

	return NTC_STORAGE_OK;
}

int ntc_storage_get_temp_range(uint8_t table_index, int16_t *temp_min,
			       int16_t *temp_max)
{
	if (temp_min == NULL || temp_max == NULL) {
		return NTC_STORAGE_ERR_INVALID;
	}

	if (table_index >= NTC_TABLE_MAX_COUNT) {
		return NTC_STORAGE_ERR_RANGE;
	}

	/* Check if table exists */
	uint8_t check_byte;
	int ret = flash_read_data(NTC_TABLE_ADDR(table_index), &check_byte, 1);
	if (ret != NTC_STORAGE_OK) {
		return ret;
	}

	if (check_byte == 0xFF) {
		return NTC_STORAGE_ERR_NOT_FOUND;
	}

	/* Verify magic number */
	uint32_t magic;
	ret = flash_read_data(NTC_TABLE_ADDR(table_index), &magic, sizeof(uint32_t));
	if (ret != NTC_STORAGE_OK) {
		return ret;
	}

	if (magic != NTC_MAGIC_NTC_TABLE) {
		return NTC_STORAGE_ERR_INVALID;
	}

	/* Read table header (skip magic_num + CRC32) */
	struct ntc_table_header header;
	ret = flash_read_data(NTC_TABLE_ADDR(table_index) + sizeof(uint32_t) + sizeof(uint32_t),
			     &header, sizeof(struct ntc_table_header));
	if (ret != NTC_STORAGE_OK) {
		return ret;
	}

	/* Validate header fields */
	if (header.data_length == 0 || header.data_length > NTC_TABLE_MAX_ENTRIES) {
		return NTC_STORAGE_ERR_INVALID;
	}

	if (header.temp_step == 0) {
		return NTC_STORAGE_ERR_INVALID;
	}

	*temp_min = header.temp_min;
	*temp_max = header.temp_min +
		   (int16_t)(header.data_length - 1) * header.temp_step;

	return NTC_STORAGE_OK;
}

int ntc_storage_delete_table(uint8_t table_index)
{
	if (table_index >= NTC_TABLE_MAX_COUNT) {
		return NTC_STORAGE_ERR_RANGE;
	}

	if (flash_dev == NULL) {
		return NTC_STORAGE_ERR_IO;
	}

	/* Erase the sector */
	int ret = flash_erase(flash_dev, NTC_TABLE_ADDR(table_index),
			     NTC_STORAGE_NTC_TABLE_SIZE);
	if (ret != 0) {
		return NTC_STORAGE_ERR_IO;
	}

	return NTC_STORAGE_OK;
}

int ntc_storage_table_exists(uint8_t table_index, bool *is_used)
{
	if (is_used == NULL) {
		return NTC_STORAGE_ERR_INVALID;
	}

	if (table_index >= NTC_TABLE_MAX_COUNT) {
		return NTC_STORAGE_ERR_RANGE;
	}

	/* Read first byte of table */
	uint8_t first_byte;
	int ret = flash_read_data(NTC_TABLE_ADDR(table_index), &first_byte, 1);
	if (ret != NTC_STORAGE_OK) {
		return ret;
	}

	/* If first byte is 0xFF, sector is erased (empty) */
	*is_used = (first_byte != 0xFF);

	return NTC_STORAGE_OK;
}

int ntc_storage_list_tables(uint8_t *table_indices, uint8_t max_count,
			    uint8_t *count)
{
	if (table_indices == NULL || count == NULL) {
		return NTC_STORAGE_ERR_INVALID;
	}

	*count = 0;

	for (uint8_t i = 0; i < NTC_TABLE_MAX_COUNT && *count < max_count; i++) {
		bool exists;
		int ret = ntc_storage_table_exists(i, &exists);
		if (ret == NTC_STORAGE_OK && exists) {
			table_indices[*count] = i;
			(*count)++;
		}
	}

	return NTC_STORAGE_OK;
}


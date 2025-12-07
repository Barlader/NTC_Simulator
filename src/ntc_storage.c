/*
 * NTC Storage Module
 * 
 * This module handles unified file storage in flash memory.
 * All files use a common header structure with CRC32 validation.
 */

#include "ntc_storage.h"
#include "gd25qxx.h"
#include <zephyr/sys/util.h>
#include <zephyr/sys/printk.h>
#include <zephyr/kernel.h>
#include <string.h>

/* Flash device instance */
static struct gd25qxx_device g_flash_dev;

/* Static buffer for header operations (256 bytes for page alignment) */
static uint8_t g_header_buffer[STORAGE_PAGE_SIZE];

/**
 * @brief Calculate CRC32 checksum
 * 
 * CRC32 implementation for data validation.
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
 * @brief Convert file_id to physical flash address
 */
static uint32_t file_id_to_address(uint8_t file_id)
{
	if (file_id <= 0x09) {
		/* NTC table files: 0x00-0x09 */
		return STORAGE_NTC_TABLE_BASE + (file_id * STORAGE_SECTOR_SIZE);
	} else if (file_id == STORAGE_FILE_ID_PARAMETER_SETTING) {
		/* Parameter settings file */
		return STORAGE_PARAMETER_SETTING_BASE;
	} else if (file_id == STORAGE_FILE_ID_FIRMWARE) {
		/* Firmware file */
		return STORAGE_FIRMWARE_BASE;
	}
	return 0xFFFFFFFF;
}

/**
 * @brief Get file type from file_id
 */
static uint8_t file_id_to_type(uint8_t file_id)
{
	if (file_id <= 0x09) {
		return STORAGE_FILE_TYPE_NTC_TABLE;
	} else if (file_id == STORAGE_FILE_ID_PARAMETER_SETTING) {
		return STORAGE_FILE_TYPE_PARAMETER_SETTING;
	} else if (file_id == STORAGE_FILE_ID_FIRMWARE) {
		return STORAGE_FILE_TYPE_FIRMWARE;
	}
	return 0;
}

/**
 * @brief Read file header from flash
 */
static int read_file_header(uint32_t base_addr, struct storage_file_header *header)
{
	int ret;
	/* Read first page (256 bytes) which contains the header */
	ret = gd25qxx_read(&g_flash_dev, base_addr, g_header_buffer, STORAGE_PAGE_SIZE);
	if (ret != 0) {
		return STORAGE_ERR_IO;
	}
	/* Copy header from buffer (first 12 bytes) */
	memcpy(header, g_header_buffer, sizeof(struct storage_file_header));
	return STORAGE_OK;
}

/**
 * @brief Write file header to flash
 */
static int write_file_header(uint32_t base_addr, const struct storage_file_header *header)
{
	int ret;
	bool needs_erase = false;
	/* Read current page content to check if erase is needed */
	ret = gd25qxx_read(&g_flash_dev, base_addr, g_header_buffer, STORAGE_PAGE_SIZE);
	if (ret != 0) {
		return STORAGE_ERR_IO;
	}
	/* Check if sector needs erase */
	for (size_t i = 0; i < STORAGE_PAGE_SIZE; i++) {
		if (g_header_buffer[i] != 0xFF) {
			needs_erase = true;
			break;
		}
	}
	if (needs_erase) {
		/* Erase sector */
		uint32_t sector_addr = base_addr & ~(STORAGE_SECTOR_SIZE - 1);
		ret = gd25qxx_sector_erase(&g_flash_dev, sector_addr);
		if (ret != 0) {
			return STORAGE_ERR_IO;
		}
	}
	/* Prepare header buffer: header + padding to 256 bytes */
	memset(g_header_buffer, 0xFF, STORAGE_PAGE_SIZE);
	memcpy(g_header_buffer, header, sizeof(struct storage_file_header));
	/* Write header page */
	ret = gd25qxx_write(&g_flash_dev, base_addr, g_header_buffer, STORAGE_PAGE_SIZE);
	if (ret != 0) {
		return STORAGE_ERR_IO;
	}
	return STORAGE_OK;
}

/**
 * @brief Get file physical address from file_id
 */
uint32_t storage_file_id_to_address(uint8_t file_id)
{
	return file_id_to_address(file_id);
}

/**
 * @brief Initialize storage module
 */
int storage_init(void)
{
	int ret;
	uint8_t jedec_id[3] = {0};
	const struct device *spi_dev = DEVICE_DT_GET(STORAGE_FLASH_SPI_DEVICE);
	if (!device_is_ready(spi_dev)) {
		printk("Storage: SPI device not ready\r\n");
		return STORAGE_ERR_IO;
	}
	ret = gd25qxx_init(&g_flash_dev, spi_dev, STORAGE_FLASH_SPI_FREQ);
	if (ret != 0) {
		printk("Storage: Failed to initialize flash\r\n");
		return STORAGE_ERR_IO;
	}
	/* Verify flash by reading JEDEC ID */
	ret = gd25qxx_read_jedec_id(&g_flash_dev, jedec_id);
	if (ret != 0) {
		printk("Storage: Failed to read JEDEC ID\r\n");
		return STORAGE_ERR_IO;
	}
	printk("Storage: Flash initialized, JEDEC ID: 0x%02X 0x%02X 0x%02X\r\n",
	       jedec_id[0], jedec_id[1], jedec_id[2]);
	return STORAGE_OK;
}

/**
 * @brief Read file data from storage
 */
int storage_file_read(uint8_t file_id, uint8_t *data, size_t max_read_length,
		      size_t *actual_length)
{
	int ret;
	uint32_t base_addr = file_id_to_address(file_id);
	if (base_addr == 0xFFFFFFFF) {
		return STORAGE_ERR_INVALID;
	}
	if (data == NULL || max_read_length == 0) {
		return STORAGE_ERR_INVALID;
	}
	/* Read header */
	struct storage_file_header header;
	ret = read_file_header(base_addr, &header);
	if (ret != STORAGE_OK) {
		return ret;
	}
	/* Validate magic number */
	if (header.magic != STORAGE_FILE_MAGIC) {
		return STORAGE_ERR_NOT_FOUND;
	}
	/* Validate file type */
	uint8_t expected_type = file_id_to_type(file_id);
	if (header.file_type != expected_type) {
		return STORAGE_ERR_INVALID;
	}
	/* Check if file has data */
	if (header.data_length == 0) {
		if (actual_length != NULL) {
			*actual_length = 0;
		}
		return STORAGE_OK;
	}
	/* Calculate read length */
	size_t read_len = (max_read_length < header.data_length) ?
			  max_read_length : header.data_length;
	/* Read data (skip header page) */
	uint32_t data_addr = base_addr + STORAGE_PAGE_SIZE;
	ret = gd25qxx_read(&g_flash_dev, data_addr, data, read_len);
	if (ret != 0) {
		return STORAGE_ERR_IO;
	}
	/* Verify CRC32 */
	uint32_t calculated_crc = calculate_crc32(data, header.data_length);
	if (calculated_crc != header.crc32) {
		return STORAGE_ERR_CHECKSUM;
	}
	if (actual_length != NULL) {
		*actual_length = read_len;
	}
	return STORAGE_OK;
}

/**
 * @brief Write file data to storage
 */
int storage_file_write(uint8_t file_id, uint32_t offset, size_t data_length,
		       const uint8_t *data)
{
	int ret;
	uint32_t base_addr = file_id_to_address(file_id);
	if (base_addr == 0xFFFFFFFF) {
		return STORAGE_ERR_INVALID;
	}
	if (data == NULL || data_length == 0) {
		return STORAGE_ERR_INVALID;
	}
	/* Check offset + data_length doesn't exceed max file size */
	if (offset + data_length > STORAGE_MAX_FILE_SIZE) {
		return STORAGE_ERR_RANGE;
	}
	/* If offset is 0, check if header exists, if not write header first */
	if (offset == 0) {
		struct storage_file_header header;
		ret = read_file_header(base_addr, &header);
		/* If header doesn't exist or magic is invalid, write new header */
		if (ret != STORAGE_OK || header.magic != STORAGE_FILE_MAGIC) {
			header.magic = STORAGE_FILE_MAGIC;
			header.file_type = file_id_to_type(file_id);
			header.reserved = 0;
			header.data_length = 0; /* Will be updated in storage_file_update_header() */
			header.crc32 = 0; /* Will be updated in storage_file_update_header() */
			ret = write_file_header(base_addr, &header);
			if (ret != STORAGE_OK) {
				return ret;
			}
		}
	}
	/* Calculate data write address (skip header page) */
	uint32_t data_addr = base_addr + STORAGE_PAGE_SIZE + offset;
	/* Check if we need to erase sector */
	uint32_t sector_addr = base_addr & ~(STORAGE_SECTOR_SIZE - 1);
	/* Check first page of data area to see if erase is needed */
	uint32_t first_data_page = data_addr & ~(STORAGE_PAGE_SIZE - 1);
	uint8_t check_buf[STORAGE_PAGE_SIZE];
	ret = gd25qxx_read(&g_flash_dev, first_data_page, check_buf, STORAGE_PAGE_SIZE);
	if (ret == 0) {
		bool needs_erase = false;
		for (size_t i = 0; i < STORAGE_PAGE_SIZE; i++) {
			if (check_buf[i] != 0xFF) {
				needs_erase = true;
				break;
			}
		}
		if (needs_erase) {
			ret = gd25qxx_sector_erase(&g_flash_dev, sector_addr);
			if (ret != 0) {
				return STORAGE_ERR_IO;
			}
		}
	}
	/* Write data in page-aligned chunks */
	size_t remaining = data_length;
	const uint8_t *src = data;
	uint32_t current_addr = data_addr;
	while (remaining > 0) {
		/* Calculate chunk size (respect page boundary) */
		uint32_t chunk_start = current_addr & ~(STORAGE_PAGE_SIZE - 1);
		uint32_t chunk_offset = current_addr - chunk_start;
		size_t chunk_size = STORAGE_PAGE_SIZE - chunk_offset;
		if (chunk_size > remaining) {
			chunk_size = remaining;
		}
		/* Prepare page buffer */
		uint8_t page_buf[STORAGE_PAGE_SIZE];
		/* Read existing page data if not at page start or not full page */
		if (chunk_offset > 0 || chunk_size < STORAGE_PAGE_SIZE) {
			ret = gd25qxx_read(&g_flash_dev, chunk_start, page_buf, STORAGE_PAGE_SIZE);
			if (ret != 0) {
				return STORAGE_ERR_IO;
			}
		} else {
			memset(page_buf, 0xFF, STORAGE_PAGE_SIZE);
		}
		/* Copy data into page buffer */
		memcpy(&page_buf[chunk_offset], src, chunk_size);
		/* Write page */
		ret = gd25qxx_write(&g_flash_dev, chunk_start, page_buf, STORAGE_PAGE_SIZE);
		if (ret != 0) {
			return STORAGE_ERR_IO;
		}
		/* Advance */
		src += chunk_size;
		current_addr += chunk_size;
		remaining -= chunk_size;
	}
	return STORAGE_OK;
}

/**
 * @brief Update file header (CRC32 and data_length)
 */
int storage_file_update_header(uint8_t file_id, uint32_t file_size)
{
	int ret;
	uint32_t base_addr = file_id_to_address(file_id);
	if (base_addr == 0xFFFFFFFF) {
		return STORAGE_ERR_INVALID;
	}
	if (file_size > STORAGE_MAX_FILE_SIZE) {
		return STORAGE_ERR_RANGE;
	}
	/* Read current header */
	struct storage_file_header header;
	ret = read_file_header(base_addr, &header);
	if (ret != STORAGE_OK) {
		return ret;
	}
	/* Validate magic */
	if (header.magic != STORAGE_FILE_MAGIC) {
		return STORAGE_ERR_NOT_FOUND;
	}
	/* Read all file data to calculate CRC32 */
	/* Use static buffer to avoid large stack allocation */
	uint8_t *data_buf = k_malloc(file_size);
	if (data_buf == NULL) {
		return STORAGE_ERR_IO;
	}
	uint32_t data_addr = base_addr + STORAGE_PAGE_SIZE;
	ret = gd25qxx_read(&g_flash_dev, data_addr, data_buf, file_size);
	if (ret != 0) {
		k_free(data_buf);
		return STORAGE_ERR_IO;
	}
	/* Calculate CRC32 */
	uint32_t crc32 = calculate_crc32(data_buf, file_size);
	k_free(data_buf);
	/* Update header */
	header.data_length = (uint16_t)file_size;
	header.crc32 = crc32;
	/* Write updated header */
	ret = write_file_header(base_addr, &header);
	if (ret != STORAGE_OK) {
		return ret;
	}
	return STORAGE_OK;
}

/**
 * @brief Validate file header and CRC32
 */
int storage_file_validate(uint8_t file_id)
{
	int ret;
	uint32_t base_addr = file_id_to_address(file_id);
	if (base_addr == 0xFFFFFFFF) {
		return STORAGE_ERR_INVALID;
	}
	/* Read header */
	struct storage_file_header header;
	ret = read_file_header(base_addr, &header);
	if (ret != STORAGE_OK) {
		return ret;
	}
	/* Validate magic */
	if (header.magic != STORAGE_FILE_MAGIC) {
		return STORAGE_ERR_NOT_FOUND;
	}
	/* Validate file type */
	uint8_t expected_type = file_id_to_type(file_id);
	if (header.file_type != expected_type) {
		return STORAGE_ERR_INVALID;
	}
	/* If no data, consider it valid */
	if (header.data_length == 0) {
		return STORAGE_OK;
	}
	/* Read data and verify CRC32 */
	uint8_t *data_buf = k_malloc(header.data_length);
	if (data_buf == NULL) {
		return STORAGE_ERR_IO;
	}
	uint32_t data_addr = base_addr + STORAGE_PAGE_SIZE;
	ret = gd25qxx_read(&g_flash_dev, data_addr, data_buf, header.data_length);
	if (ret != 0) {
		k_free(data_buf);
		return STORAGE_ERR_IO;
	}
	/* Calculate and verify CRC32 */
	uint32_t calculated_crc = calculate_crc32(data_buf, header.data_length);
	k_free(data_buf);
	if (calculated_crc != header.crc32) {
		return STORAGE_ERR_CHECKSUM;
	}
	return STORAGE_OK;
}

/**
 * @brief Delete file from storage
 */
int storage_file_delete(uint8_t file_id, uint32_t size)
{
	int ret;
	uint32_t base_addr = file_id_to_address(file_id);
	if (base_addr == 0xFFFFFFFF) {
		return STORAGE_ERR_INVALID;
	}

	/* Erase the entire sector containing the file */
	uint32_t sector_addr = base_addr & ~(STORAGE_SECTOR_SIZE - 1);
	ret = gd25qxx_sector_erase(&g_flash_dev, sector_addr);
	if (ret != 0) {
		return STORAGE_ERR_IO;
	}
	return STORAGE_OK;
}

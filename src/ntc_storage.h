#ifndef _NTC_STORAGE_H_
#define _NTC_STORAGE_H_

#include <stdint.h>
#include <stdbool.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>

/* Flash device definition - use macro instead of API */
#define STORAGE_FLASH_SPI_DEVICE		DT_NODELABEL(spi1)
#define STORAGE_FLASH_SPI_FREQ		8000000

/* Storage sector size */
#define STORAGE_SECTOR_SIZE		4096	/* 4kB sector size */
#define STORAGE_PAGE_SIZE		256	/* Flash page size for alignment */

/* File ID definitions */
#define STORAGE_FILE_ID_PARAMETER_SETTING	0x10	/* Parameter settings file */
#define STORAGE_FILE_ID_FIRMWARE		0xFF	/* Firmware file (for future) */
/* NTC table file IDs: 0x00-0x09 (10 tables) */

/* File type definitions */
#define STORAGE_FILE_TYPE_NTC_TABLE		0x01
#define STORAGE_FILE_TYPE_PARAMETER_SETTING	0x02
#define STORAGE_FILE_TYPE_FIRMWARE		0x03

/* Storage region address definitions */
#define STORAGE_NTC_TABLE_BASE		0x5000	/* NTC table region: 0x5000-0xEFFF (40kB, 10 tables) */
#define STORAGE_PARAMETER_SETTING_BASE	0x0000	/* Parameter setting: 0x0000-0x0FFF (4kB) */
#define STORAGE_FIRMWARE_BASE		0xF000	/* Firmware region: 0xF000-0xFFFF (4kB, for future) */

/* Maximum file size per sector (excluding header) */
#define STORAGE_MAX_FILE_SIZE		(STORAGE_SECTOR_SIZE - STORAGE_PAGE_SIZE)

/* Magic number for file header identification */
#define STORAGE_FILE_MAGIC		0x4E544346	/* "NTCF" in ASCII */

/* Return codes */
#define STORAGE_OK			0
#define STORAGE_ERR_INVALID		-1
#define STORAGE_ERR_NOT_FOUND		-2
#define STORAGE_ERR_FULL		-3
#define STORAGE_ERR_CHECKSUM		-4
#define STORAGE_ERR_IO			-5
#define STORAGE_ERR_RANGE		-6

/**
 * @brief Unified file header structure
 * 
 * All files stored in flash have this header structure at the beginning.
 * Header is stored in the first page (256 bytes) for alignment.
 * Total header size: 12 bytes (minimal), padded to 256 bytes for page alignment.
 */
struct storage_file_header {
	uint32_t magic;		/* Magic number: 0x4E544346 ("NTCF" in ASCII) */
	uint8_t file_type;	/* File type: NTC_TABLE, PARAMETER_SETTING, FIRMWARE */
	uint8_t reserved;	/* Reserved for future use */
	uint16_t data_length;	/* Data length (excluding header) in bytes */
	uint32_t crc32;		/* CRC32 checksum of data (excluding header) */
	/* Note: Header is padded to 256 bytes (STORAGE_PAGE_SIZE) for page alignment */
} __packed;

/**
 * @brief Initialize storage module
 * 
 * This function initializes the flash driver and reads stored data.
 * Must be called before any other storage operations.
 * 
 * @return 0 on success, negative error code on failure
 */
int storage_init(void);

/**
 * @brief Read file data from storage
 * 
 * This function reads file data based on file_id.
 * The file header is validated (magic, CRC32) before returning data.
 * 
 * @param file_id File ID:
 *   - 0x00-0x09: NTC table files
 *   - 0x10: Parameter settings file
 *   - 0xFF: Firmware file (for future)
 * @param data Output buffer for file data (excluding header)
 * @param max_read_length Maximum bytes to read
 * @param actual_length Output: actual bytes read (can be NULL)
 * @return 0 on success, negative error code on failure
 */
int storage_file_read(uint8_t file_id, uint8_t *data, size_t max_read_length,
		      size_t *actual_length);

/**
 * @brief Write file data to storage
 * 
 * This function writes file data to flash at specified offset.
 * The file header is written at the beginning of the sector (first page, 256 bytes).
 * Data is written starting after the header.
 * 
 * @param file_id File ID (0x00-0x09 for NTC tables, 0x10 for parameters, 0xFF for firmware)
 * @param offset Offset from file start (excluding header), in bytes
 * @param data_length Length of data to write, in bytes
 * @param data Pointer to data to write
 * @return 0 on success, negative error code on failure
 */
int storage_file_write(uint8_t file_id, uint32_t offset, size_t data_length,
		       const uint8_t *data);

/**
 * @brief Update file header (CRC32 and data_length)
 * 
 * This function updates the file header with calculated CRC32 and data_length.
 * Should be called after file write is complete (e.g., in FILE_END handler).
 * 
 * @param file_id File ID
 * @param file_size Total file size (data length, excluding header)
 * @param crc32 Pre-calculated CRC32 checksum
 * @return 0 on success, negative error code on failure
 */
int storage_file_update_header(uint8_t file_id, uint32_t file_size, uint32_t crc32);

/**
 * @brief Calculate CRC32 checksum
 * 
 * Calculate CRC32 checksum for a data buffer.
 * 
 * @param data Data buffer
 * @param len Data length
 * @return CRC32 checksum value
 */
uint32_t storage_calculate_crc32(const uint8_t *data, size_t len);

/**
 * @brief Update CRC32 incrementally
 * 
 * This function updates CRC32 checksum with new data.
 * Initial value should be 0xFFFFFFFF.
 * 
 * @param crc Current CRC32 value (should be 0xFFFFFFFF initially)
 * @param data Data buffer
 * @param len Data length
 * @return Updated CRC32 value
 */
uint32_t storage_update_crc32(uint32_t crc, const uint8_t *data, size_t len);

/**
 * @brief Get file physical address from file_id
 * 
 * This is an internal helper function, but can be used for debugging.
 * 
 * @param file_id File ID
 * @return Physical flash address, or 0xFFFFFFFF if invalid
 */
uint32_t storage_file_id_to_address(uint8_t file_id);

/**
 * @brief Read file header from storage
 * 
 * Read file header structure from flash.
 * 
 * @param file_id File ID
 * @param header Output buffer for file header
 * @return 0 on success, negative error code on failure
 */
int storage_file_read_header(uint8_t file_id, struct storage_file_header *header);

/**
 * @brief Read file data from storage (without validation)
 * 
 * Read file data from flash without CRC32 validation.
 * This function just reads raw data starting after the header page.
 * 
 * @param file_id File ID
 * @param data Output buffer for file data
 * @param length Number of bytes to read
 * @return 0 on success, negative error code on failure
 */
int storage_file_read_data(uint8_t file_id, uint8_t *data, size_t length);

/**
 * @brief Validate file header and CRC32
 * 
 * Validate file header and CRC32 checksum.
 * 
 * @param header File header structure
 * @param data File data buffer (can be NULL if header.data_length == 0)
 * @param file_id File ID (for file type validation)
 * @return 0 if valid, negative error code on failure
 */
int storage_file_validate(const struct storage_file_header *header,
			  const uint8_t *data, uint8_t file_id);

/**
 * @brief Delete file from storage
 * 
 * This function erases the entire sector containing the file.
 * Before deletion, it verifies that the file size matches the expected size.
 * After deletion, the file will be considered as not existing.
 * 
 * @param file_id File ID to delete
 * @param size Expected file size (data length, excluding header). Use 0 to skip verification.
 * @return 0 on success, negative error code on failure
 */
int storage_file_delete(uint8_t file_id, uint32_t size);

#endif /* _NTC_STORAGE_H_ */

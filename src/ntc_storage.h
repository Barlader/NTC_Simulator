#ifndef _NTC_STORAGE_H_
#define _NTC_STORAGE_H_

#include <stdint.h>
#include <stdbool.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>

/* Storage region size definitions */
#define NTC_STORAGE_SECTOR_SIZE		4096	/* 4kB sector size */
#define NTC_STORAGE_CONFIG_SIZE		NTC_STORAGE_SECTOR_SIZE
#define NTC_STORAGE_CHANNEL_SIZE	NTC_STORAGE_SECTOR_SIZE
#define NTC_STORAGE_NTC_TABLE_SIZE	NTC_STORAGE_SECTOR_SIZE

/* Storage region address definitions */
#define NTC_STORAGE_CONFIG_BASE		0x0000	/* Config region: 0x0000-0x0FFF (4kB) */
#define NTC_STORAGE_CHANNEL_BASE	0x1000	/* Channel config region: 0x1000-0x4FFF (16kB) */
#define NTC_STORAGE_NTC_TABLE_BASE	0x5000	/* NTC table region: 0x5000-0xEFFF (40kB) */

/* Channel and table count */
#define NTC_CHANNEL_COUNT		4
#define NTC_TABLE_MAX_COUNT		10

/* Invalid table index */
#define NTC_TABLE_INDEX_INVALID		0xFF

/* NTC table parameters */
#define NTC_MANUFACTURER_NAME_LEN	12
#define NTC_TABLE_MAX_ENTRIES		1000	/* Maximum resistance entries per table */

/* Magic numbers for data structure identification */
#define NTC_MAGIC_SYSTEM_CONFIG		0x4E544353	/* "NTCS" in ASCII */
#define NTC_MAGIC_CHANNEL_CONFIG	0x4E544343	/* "NTCC" in ASCII */
#define NTC_MAGIC_NTC_TABLE		0x4E544354	/* "NTCT" in ASCII */

/* Return codes */
#define NTC_STORAGE_OK			0
#define NTC_STORAGE_ERR_INVALID		-1
#define NTC_STORAGE_ERR_NOT_FOUND	-2
#define NTC_STORAGE_ERR_FULL		-3
#define NTC_STORAGE_ERR_CHECKSUM		-4
#define NTC_STORAGE_ERR_IO		-5
#define NTC_STORAGE_ERR_RANGE		-6

/**
 * @brief System configuration structure
 * 
 * Total size: 4kB (4096 bytes)
 * CRC32 is calculated over all data except magic_num and crc32 fields
 */
struct ntc_system_config {
	uint32_t magic_num;		/* Magic number for structure identification */
	uint32_t crc32;			/* CRC32 checksum of following data */
	uint32_t reference_voltage;	/* System reference voltage in mV */
	uint8_t backlight_brightness;	/* Backlight brightness (0-255) */
	uint8_t reserved[4083];		/* Reserved for future use (4kB total) */
} __packed;

/**
 * @brief Channel configuration structure
 * 
 * Total size: 4kB (4096 bytes)
 * CRC32 is calculated over all data except magic_num and crc32 fields
 */
struct ntc_channel_config {
	uint32_t magic_num;		/* Magic number for structure identification */
	uint32_t crc32;			/* CRC32 checksum of following data */
	uint32_t pullup_resistor;	/* Pull-up resistor in ohms */
	uint32_t reference_voltage;	/* Channel reference voltage in mV */
	uint8_t ntc_table_index;	/* NTC table index (0-9, 0xFF=not selected) */
	int16_t current_temp;		/* Current temperature in 0.1°C units */
	uint8_t reserved[4073];		/* Reserved for future use (4kB total) */
} __packed;

/**
 * @brief NTC table structure
 * 
 * Variable size structure, maximum 4kB per table
 * Structure layout:
 * - Magic number (fixed size, at the beginning)
 * - CRC32 (fixed size)
 * - Header (fixed size)
 * - Resistance table (variable size based on data_length)
 * - Manufacturer name and part number (fixed size)
 * 
 * CRC32 is calculated over all data except magic_num and crc32 fields
 */
struct ntc_table_header {
	int16_t temp_min;		/* Minimum temperature in 0.1°C units */
	uint8_t temp_step;		/* Temperature step in 0.1°C units */
	uint16_t data_length;		/* Number of resistance entries */
	/* Resistance table follows: uint32_t resistance_table[data_length] */
	/* Manufacturer name and part number follow at the end */
} __packed;

/**
 * @brief NTC table metadata (for query operations)
 */
struct ntc_table_info {
	int16_t temp_min;		/* Minimum temperature in 0.1°C units */
	uint8_t temp_step;		/* Temperature step in 0.1°C units */
	uint16_t data_length;		/* Number of resistance entries */
	char manufacturer[NTC_MANUFACTURER_NAME_LEN];	/* Manufacturer name */
	uint32_t part_number;		/* Part number */
};

/**
 * @brief Set flash device for storage operations
 * 
 * This function sets the flash device to use for storage operations.
 * Must be called before any other storage operations.
 * 
 * @param dev Flash device pointer
 * @return 0 on success, negative error code on failure
 */
int ntc_storage_set_flash_device(const struct device *dev);

/**
 * @brief Initialize NTC storage module
 * 
 * This function initializes the flash driver and validates stored data.
 * Note: ntc_storage_set_flash_device() must be called first.
 * 
 * @return 0 on success, negative error code on failure
 */
int ntc_storage_init(void);

/**
 * @brief Read system configuration
 * 
 * @param config Output buffer for system configuration
 * @return 0 on success, negative error code on failure
 */
int ntc_storage_read_system_config(struct ntc_system_config *config);

/**
 * @brief Write system configuration
 * 
 * @param config System configuration to write
 * @return 0 on success, negative error code on failure
 */
int ntc_storage_write_system_config(const struct ntc_system_config *config);

/**
 * @brief Read channel configuration
 * 
 * @param channel Channel number (0-3)
 * @param config Output buffer for channel configuration
 * @return 0 on success, negative error code on failure
 */
int ntc_storage_read_channel_config(uint8_t channel,
				    struct ntc_channel_config *config);

/**
 * @brief Write channel configuration
 * 
 * @param channel Channel number (0-3)
 * @param config Channel configuration to write
 * @return 0 on success, negative error code on failure
 */
int ntc_storage_write_channel_config(uint8_t channel,
				     const struct ntc_channel_config *config);

/**
 * @brief Load NTC table from binary data
 * 
 * This function loads an NTC table from binary data and stores it in flash.
 * It will find the first available slot or overwrite an existing table.
 * 
 * @param data Pointer to binary table data
 * @param size Size of binary data in bytes
 * @param table_index Output: assigned table index (0-9)
 * @return 0 on success, negative error code on failure
 */
int ntc_storage_load_table(const uint8_t *data, size_t size,
			   uint8_t *table_index);

/**
 * @brief Read NTC table header information
 * 
 * @param table_index Table index (0-9)
 * @param info Output buffer for table information
 * @return 0 on success, negative error code on failure
 */
int ntc_storage_get_table_info(uint8_t table_index,
			       struct ntc_table_info *info);

/**
 * @brief Get resistance value for given temperature
 * 
 * This function looks up the resistance value for a given temperature
 * using linear interpolation if necessary.
 * 
 * @param table_index Table index (0-9)
 * @param temperature Temperature in 0.1°C units
 * @param resistance Output: resistance value in ohms
 * @return 0 on success, negative error code on failure
 */
int ntc_storage_get_resistance(uint8_t table_index, int16_t temperature,
			       uint32_t *resistance);

/**
 * @brief Get temperature range for NTC table
 * 
 * @param table_index Table index (0-9)
 * @param temp_min Output: minimum temperature in 0.1°C units
 * @param temp_max Output: maximum temperature in 0.1°C units
 * @return 0 on success, negative error code on failure
 */
int ntc_storage_get_temp_range(uint8_t table_index, int16_t *temp_min,
			       int16_t *temp_max);

/**
 * @brief Delete NTC table
 * 
 * This function erases the specified NTC table slot.
 * 
 * @param table_index Table index to delete (0-9)
 * @return 0 on success, negative error code on failure
 */
int ntc_storage_delete_table(uint8_t table_index);

/**
 * @brief Check if NTC table slot is used
 * 
 * @param table_index Table index to check (0-9)
 * @param is_used Output: true if table exists, false otherwise
 * @return 0 on success, negative error code on failure
 */
int ntc_storage_table_exists(uint8_t table_index, bool *is_used);

/**
 * @brief List all available NTC tables
 * 
 * @param table_indices Output array for table indices
 * @param max_count Maximum number of indices to return
 * @param count Output: actual number of tables found
 * @return 0 on success, negative error code on failure
 */
int ntc_storage_list_tables(uint8_t *table_indices, uint8_t max_count,
			    uint8_t *count);

#endif /* _NTC_STORAGE_H_ */


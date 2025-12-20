/**
 * @file ntc_table_manager.h
 * @brief NTC table management for multiple channels
 */

#ifndef _NTC_TABLE_MANAGER_H_
#define _NTC_TABLE_MANAGER_H_

#include <stdint.h>
#include <stdbool.h>
#include "ntc_storage.h"

/* Number of channels */
#define NTC_CHANNEL_COUNT		4

/* Maximum NTC table data buffer size (1.1kB = 1126 bytes) */
#define NTC_TABLE_DATA_BUF_SIZE	1126

/* Invalid NTC table index */
#define NTC_TABLE_INVALID_IDX	0xFF

/**
 * @brief Initialize NTC table manager
 * 
 * Load NTC tables for all channels based on their current ntc_idx parameter settings.
 * This function should be called after storage_init() and parameter loading.
 * 
 * @return 0 on success, negative error code on failure
 */
int ntc_table_manager_init(void);

/**
 * @brief Load NTC table for a specific channel
 * 
 * Load NTC table from storage based on channel's ntc_idx parameter.
 * 
 * @param channel Channel number (0-3)
 * @return 0 on success, negative error code on failure
 */
int ntc_table_load_for_channel(uint8_t channel);

/**
 * @brief Reload NTC table for a specific channel
 * 
 * Force reload NTC table even if it's already loaded.
 * Useful when channel's ntc_idx parameter has changed.
 * 
 * @param channel Channel number (0-3)
 * @return 0 on success, negative error code on failure
 */
int ntc_table_reload_for_channel(uint8_t channel);

/**
 * @brief Get NTC table data buffer for a channel
 * 
 * @param channel Channel number (0-3)
 * @return Pointer to NTC table data buffer, or NULL if not loaded or invalid channel
 */
const uint8_t *ntc_table_get_data(uint8_t channel);

/**
 * @brief Get loaded NTC table index for a channel
 * 
 * @param channel Channel number (0-3)
 * @return NTC table index (0-9), or NTC_TABLE_INVALID_IDX if not loaded
 */
uint8_t ntc_table_get_loaded_index(uint8_t channel);

/**
 * @brief Check if NTC table is loaded for a channel
 * 
 * @param channel Channel number (0-3)
 * @return true if loaded, false otherwise
 */
bool ntc_table_is_loaded(uint8_t channel);

/**
 * @brief Get NTC table header for a channel
 * 
 * @param channel Channel number (0-3)
 * @param header Output buffer for header (can be NULL)
 * @return 0 on success, negative error code on failure
 */
int ntc_table_get_header(uint8_t channel, struct storage_file_header *header);

/**
 * @brief Reload NTC table for all channels using the specified table
 * 
 * When an NTC table is updated (e.g., via UART file transfer), this function
 * reloads the table for all channels that are currently using it.
 * 
 * @param table_id NTC table ID (0-9)
 * @return Number of channels successfully reloaded (0-4), negative on error
 */
int ntc_table_reload_by_table_id(uint8_t table_id);

#endif /* _NTC_TABLE_MANAGER_H_ */


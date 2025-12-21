/**
 * @file uart_protocol.h
 * @brief UART communication protocol implementation
 *
 * This module implements a frame-based UART protocol for NTC simulator communication.
 * Protocol format: [Frame Header(2)] [Command(1)] [Data Length(1)] [Data(0-255)] [Checksum(1)]
 *
 * Architecture:
 * - ISR: Receives data into FIFO buffer
 * - Thread: Parses frames, validates checksum, processes commands
 */

#ifndef _UART_PROTOCOL_H_
#define _UART_PROTOCOL_H_

#include <stdint.h>
#include <stdbool.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>

/* Protocol frame definitions */
#define UART_FRAME_HEADER_1		0xAA
#define UART_FRAME_HEADER_2		0x55
#define UART_FRAME_MAX_DATA_LEN		255
#define UART_FRAME_MAX_LEN		(2 + 1 + 1 + 255 + 1) /* header + cmd + len + data + checksum */

/* Command codes: Request from host to device */
#define UART_CMD_SET_PARAM		0x01
#define UART_CMD_GET_PARAM		0x02
#define UART_CMD_FILE_START		0x03
#define UART_CMD_FILE_DATA		0x04
#define UART_CMD_FILE_END		0x05
#define UART_CMD_SET_DAC_RAW_VOLTAGE	0x06
#define UART_CMD_GET_NTC_TABLE_START	0x07
#define UART_CMD_GET_NTC_TABLE_DATA	0x08
#define UART_CMD_GET_NTC_TABLE_END	0x09
#define UART_CMD_SAVE_PARAM		0x0A
#define UART_CMD_UPDATE_DAC_FROM_PARAM	0x0B

/* Command codes: Response from device to host */
#define UART_CMD_RESP_SET_PARAM		0x81
#define UART_CMD_RESP_GET_PARAM	0x82
#define UART_CMD_RESP_FILE_START	0x83
#define UART_CMD_RESP_FILE_DATA		0x84
#define UART_CMD_RESP_FILE_END		0x85
#define UART_CMD_RESP_SET_DAC_RAW_VOLTAGE	0x86
#define UART_CMD_RESP_GET_NTC_TABLE_START	0x87
#define UART_CMD_RESP_GET_NTC_TABLE_DATA	0x88
#define UART_CMD_RESP_GET_NTC_TABLE_END	0x89
#define UART_CMD_RESP_SAVE_PARAM		0x8A
#define UART_CMD_RESP_UPDATE_DAC_FROM_PARAM	0x8B

/* Parameter types */
/* Temperature (0x00-0x07) */
#define UART_PARAM_TYPE_CH0_TEMP	0x00
#define UART_PARAM_TYPE_CH1_TEMP	0x01
#define UART_PARAM_TYPE_CH2_TEMP	0x02
#define UART_PARAM_TYPE_CH3_TEMP	0x03
#define UART_PARAM_TYPE_CH4_TEMP	0x04
#define UART_PARAM_TYPE_CH5_TEMP	0x05
#define UART_PARAM_TYPE_CH6_TEMP	0x06
#define UART_PARAM_TYPE_CH7_TEMP	0x07
/* Resistance (0x08-0x0F) */
#define UART_PARAM_TYPE_CH0_RES		0x08
#define UART_PARAM_TYPE_CH1_RES		0x09
#define UART_PARAM_TYPE_CH2_RES		0x0A
#define UART_PARAM_TYPE_CH3_RES		0x0B
#define UART_PARAM_TYPE_CH4_RES		0x0C
#define UART_PARAM_TYPE_CH5_RES		0x0D
#define UART_PARAM_TYPE_CH6_RES		0x0E
#define UART_PARAM_TYPE_CH7_RES		0x0F
/* Reference voltage (0x10-0x17) */
#define UART_PARAM_TYPE_CH0_REF_VOLT	0x10
#define UART_PARAM_TYPE_CH1_REF_VOLT	0x11
#define UART_PARAM_TYPE_CH2_REF_VOLT	0x12
#define UART_PARAM_TYPE_CH3_REF_VOLT	0x13
#define UART_PARAM_TYPE_CH4_REF_VOLT	0x14
#define UART_PARAM_TYPE_CH5_REF_VOLT	0x15
#define UART_PARAM_TYPE_CH6_REF_VOLT	0x16
#define UART_PARAM_TYPE_CH7_REF_VOLT	0x17
/* Backlight and system */
#define UART_PARAM_TYPE_BACKLIGHT	0x18
#define UART_PARAM_TYPE_SYS_REF_VOLT	0x19
/* NTC table index (0x1A-0x21) */
#define UART_PARAM_TYPE_CH0_NTC_IDX	0x1A
#define UART_PARAM_TYPE_CH1_NTC_IDX	0x1B
#define UART_PARAM_TYPE_CH2_NTC_IDX	0x1C
#define UART_PARAM_TYPE_CH3_NTC_IDX	0x1D
#define UART_PARAM_TYPE_CH4_NTC_IDX	0x1E
#define UART_PARAM_TYPE_CH5_NTC_IDX	0x1F
#define UART_PARAM_TYPE_CH6_NTC_IDX	0x20
#define UART_PARAM_TYPE_CH7_NTC_IDX	0x21
/* Device information */
#define UART_PARAM_TYPE_SN_CODE	0x22

/* File types */
#define UART_FILE_TYPE_NTC_TABLE	0x01
#define UART_FILE_TYPE_FIRMWARE		0x02

/* NTC table count limit */
#define NTC_TABLE_MAX_COUNT		10

/* Status codes */
#define UART_STATUS_SUCCESS		0x00
#define UART_STATUS_PARAM_ERROR		0x01
#define UART_STATUS_WRITE_FAIL		0x02
#define UART_STATUS_CHECKSUM_ERROR	0x03
#define UART_STATUS_FRAME_ERROR		0x04
#define UART_STATUS_CMD_UNSUPPORTED	0x05
#define UART_STATUS_DEVICE_BUSY		0x06
#define UART_STATUS_TRANSFER_INCOMPLETE	0x07
#define UART_STATUS_FILE_ID_INVALID	0x01
#define UART_STATUS_STORAGE_FULL	0x02
#define UART_STATUS_OFFSET_ERROR	0x01
#define UART_STATUS_CHECKSUM_FAIL	0x01
#define UART_STATUS_CHANNEL_INVALID	0x01
#define UART_STATUS_OUT_OF_RANGE	0x02

/* Channel definitions */
#define UART_CHANNEL_MIN		0
#define UART_CHANNEL_MAX		7
#define UART_CHANNEL_SYSTEM		0xFF

/* Timeout definitions (milliseconds) */
#define UART_RX_TIMEOUT_MS		300
#define UART_TX_TIMEOUT_MS		300

/* Frame reception state machine */
enum uart_frame_state {
	FRAME_STATE_WAIT_HEADER_1,
	FRAME_STATE_WAIT_HEADER_2,
	FRAME_STATE_WAIT_CMD,
	FRAME_STATE_WAIT_LEN,
	FRAME_STATE_RECEIVE_DATA,
	FRAME_STATE_WAIT_CHECKSUM,
	FRAME_STATE_CHECK_CHECKSUM,
	FRAME_STATE_COMPLETE
};

/**
 * @brief Frame structure
 */
struct uart_frame {
	uint8_t cmd;
	uint8_t data_len;
	uint8_t data[UART_FRAME_MAX_DATA_LEN];
	uint8_t checksum;
};

/**
 * @brief File transfer state
 */
struct uart_file_transfer {
	bool in_progress;
	bool is_upload;		/* true = upload (read), false = download (write) */
	uint8_t file_type;
	uint8_t file_id;
	uint32_t file_size;
	uint32_t received_size;	/* For download: received bytes; For upload: sent bytes */
	uint32_t crc32;		/* CRC32 checksum (for download only) */
};

/**
 * @brief Protocol context structure
 */
struct uart_protocol_context {
	enum uart_frame_state state;
	struct uart_frame rx_frame;
	uint16_t rx_count;
	uint32_t rx_timeout_start;
	struct uart_file_transfer file_transfer;
};

/**
 * @brief Initialize UART protocol module
 *
 * This function initializes the UART protocol handler including:
 * - UART device configuration
 * - FIFO buffers for ISR/thread communication
 * - Protocol processing thread
 *
 * @param uart_dev UART device pointer (NULL to use default)
 * @return 0 on success, negative error code on failure
 */
int uart_protocol_init(const struct device *uart_dev);

/**
 * @brief Process received byte
 *
 * This function should be called from the protocol processing thread
 * for each received byte. It implements the frame state machine.
 *
 * @param byte Received byte
 */
void uart_protocol_process_byte(uint8_t byte);

/**
 * @brief Check and handle reception timeout
 *
 * Should be called periodically from the protocol processing thread
 * to handle frame reception timeouts.
 */
void uart_protocol_timeout_check(void);

/**
 * @brief Send response frame
 *
 * Helper function to build and send response frames.
 * This is called internally by command handlers.
 *
 * @param cmd Response command code
 * @param data Response data
 * @param len Response data length
 * @return 0 on success, negative error code on failure
 */
int uart_protocol_send_response(uint8_t cmd, const uint8_t *data, uint8_t len);

/**
 * @brief Get protocol context (for testing)
 *
 * @return Pointer to protocol context
 */
struct uart_protocol_context *uart_protocol_get_context(void);

#endif /* _UART_PROTOCOL_H_ */


/**
 * @file uart_ptotocol.c
 * @brief UART communication protocol implementation
 */

#include "uart_protocol.h"
#include "parameter.h"
#include "mcp4728_zbus.h"
#include "statemachine_zbus.h"
#include "ntc_storage.h"
#include "ntc_table_manager.h"

#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/sys/util.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/ring_buffer.h>
#include <zephyr/zbus/zbus.h>

/* UART device */
static const struct device *uart_dev = NULL;


/* Ring buffer for ISR/thread communication */
#define UART_RX_RINGBUF_SIZE 512

static struct ring_buf uart_rx_ringbuf;
static uint8_t uart_rx_ringbuf_data[UART_RX_RINGBUF_SIZE];


/* Protocol context */
static struct uart_protocol_context g_protocol_ctx;

/* Protocol processing thread */
#define UART_PROTOCOL_THREAD_STACK_SIZE 2048
#define UART_PROTOCOL_THREAD_PRIORITY K_LOWEST_THREAD_PRIO

K_THREAD_STACK_DEFINE(uart_protocol_thread_stack, UART_PROTOCOL_THREAD_STACK_SIZE);
static struct k_thread uart_protocol_thread;

/* UART receive buffer for ISR - not needed with IRQ API */
/* static uint8_t uart_rx_buf[64]; */

/* TX buffer not needed - using polling mode for protocol responses */

/* Static buffers to avoid stack overflow */
static uint8_t g_resp_data[256];
static uint8_t g_tx_frame[UART_FRAME_MAX_LEN];
static uint8_t g_checksum_buffer[1 + 1 + UART_FRAME_MAX_DATA_LEN];

/**
 * @brief Calculate checksum (sum of all bytes, modulo 256)
 *
 * Simple checksum: sum all bytes and return lower 8 bits
 *
 * @param data Pointer to data buffer
 * @param len Data length
 * @return Checksum value (0-255)
 */
static uint8_t calculate_checksum(const uint8_t *data, uint8_t len)
{
	uint8_t checksum = 0x00;
	for (uint8_t i = 0; i < len; i++) {
		checksum += data[i];
	}
	return checksum;
}

/**
 * @brief UART interrupt callback handler (IRQ API)
 *
 * Called from ISR context. Only performs minimal operations:
 * - Receives all available bytes from UART
 * - Puts bytes into ring buffer for thread processing
 * - No signaling - low priority polling thread handles processing
 */
static void uart_irq_callback_handler(const struct device *dev, void *user_data)
{
	ARG_UNUSED(user_data);

	uart_irq_update(dev);

	/* Process all available bytes in UART FIFO */
	/* Read all available bytes without signaling to avoid frequent task switching */
	if (uart_irq_rx_ready(dev)) {
		uint8_t byte;
		int ret = uart_fifo_read(dev, &byte, 1);
		
		if (ret > 0) {
			/* Put byte into ring buffer, discard if full */
			ring_buf_put(&uart_rx_ringbuf, &byte, 1);
		}
		
		/* Update interrupt status after reading to check for more data */
		uart_irq_update(dev);
	}

	/* TX interrupt is handled by console/printk, not by protocol */
	/* Only handle TX if we have pending protocol response to send */
	/* TX interrupt not used - protocol responses sent via polling mode */
	/* This allows printk/console to use TX without conflicts */
}

/**
 * @brief Send frame via UART (using polling mode to avoid conflicts with printk)
 *
 * @param frame Frame data
 * @param len Frame length
 * @return 0 on success, negative on error
 */
static int uart_tx_frame(const uint8_t *frame, size_t len)
{
	if (uart_dev == NULL) {
		return -ENODEV;
	}
	/* Use polling mode for TX to avoid conflicts with printk/console */
	for (size_t i = 0; i < len; i++) {
		uart_poll_out(uart_dev, frame[i]);
	}
	return 0;
}

/**
 * @brief Build and send response frame
 */
int uart_protocol_send_response(uint8_t cmd, const uint8_t *data, uint8_t len)
{
	uint8_t pos = 0;
	uint8_t checksum_data_len;
	if (len > UART_FRAME_MAX_DATA_LEN) {
		return -EINVAL;
	}
	/* Use static buffer to avoid stack overflow */
	g_tx_frame[pos++] = UART_FRAME_HEADER_1;
	g_tx_frame[pos++] = UART_FRAME_HEADER_2;
	g_tx_frame[pos++] = cmd;
	g_tx_frame[pos++] = len;
	if (len > 0 && data != NULL) {
		memcpy(&g_tx_frame[pos], data, len);
		pos += len;
	}
	checksum_data_len = 1 + 1 + len;
	uint8_t checksum = calculate_checksum(&g_tx_frame[2], checksum_data_len);
	g_tx_frame[pos++] = checksum;
	return uart_tx_frame(g_tx_frame, pos);
}

/**
 * @brief Process received byte
 */
void uart_protocol_process_byte(uint8_t byte)
{
	struct uart_protocol_context *ctx = &g_protocol_ctx;
	uint32_t now = k_uptime_get_32();
	switch (ctx->state) {
	case FRAME_STATE_WAIT_HEADER_1:
		if (byte == UART_FRAME_HEADER_1) {
			ctx->state = FRAME_STATE_WAIT_HEADER_2;
			ctx->rx_timeout_start = now;
			ctx->rx_count = 0;
			// printk("UART: Frame header 1 detected\r\n");
		}
		break;
	case FRAME_STATE_WAIT_HEADER_2:
		if (byte == UART_FRAME_HEADER_2) {
			ctx->state = FRAME_STATE_WAIT_CMD;
			// printk("UART: Frame header 2 detected\r\n");
		} else {
			ctx->state = FRAME_STATE_WAIT_HEADER_1;
		}
		break;
	case FRAME_STATE_WAIT_CMD:
		ctx->rx_frame.cmd = byte;
		ctx->state = FRAME_STATE_WAIT_LEN;
		break;
	case FRAME_STATE_WAIT_LEN:
		ctx->rx_frame.data_len = byte;
		if (byte > UART_FRAME_MAX_DATA_LEN) {
			ctx->state = FRAME_STATE_WAIT_HEADER_1;
			break;
		}
		if (byte == 0) {
			ctx->state = FRAME_STATE_WAIT_CHECKSUM;
			ctx->rx_count = 0;
		} else {
			ctx->state = FRAME_STATE_RECEIVE_DATA;
			ctx->rx_count = 0;
		}
		break;
	case FRAME_STATE_RECEIVE_DATA:
		if (ctx->rx_count < UART_FRAME_MAX_DATA_LEN) {
			ctx->rx_frame.data[ctx->rx_count++] = byte;
		}
		if (ctx->rx_count >= ctx->rx_frame.data_len) {
			ctx->state = FRAME_STATE_WAIT_CHECKSUM;
		}
		break;
	case FRAME_STATE_WAIT_CHECKSUM:
		ctx->rx_frame.checksum = byte;
		ctx->state = FRAME_STATE_COMPLETE;
		break;
	default:
		ctx->state = FRAME_STATE_WAIT_HEADER_1;
		break;
	}
	ctx->rx_timeout_start = now;
}

/**
 * @brief Check and handle reception timeout
 */
void uart_protocol_timeout_check(void)
{
	struct uart_protocol_context *ctx = &g_protocol_ctx;
	uint32_t now = k_uptime_get_32();
	if ((now - ctx->rx_timeout_start) > UART_RX_TIMEOUT_MS) {
		if (ctx->state != FRAME_STATE_WAIT_HEADER_1) {
			printk("UART: Frame reception timeout, reset state\r\n");
			ctx->state = FRAME_STATE_WAIT_HEADER_1;
			ctx->rx_count = 0;
		}
	}
}

/**
 * @brief Validate received frame checksum
 *
 * @param frame Frame to validate
 * @return true if checksum is valid, false otherwise
 */
static bool validate_frame_checksum(const struct uart_frame *frame)
{
	uint8_t checksum_data_len = 1 + 1 + frame->data_len;
	/* Use static buffer to avoid stack overflow */
	g_checksum_buffer[0] = frame->cmd;
	g_checksum_buffer[1] = frame->data_len;
	if (frame->data_len > 0) {
		memcpy(&g_checksum_buffer[2], frame->data, frame->data_len);
	}
	uint8_t calculated_checksum = calculate_checksum(g_checksum_buffer, checksum_data_len);
	return (calculated_checksum == frame->checksum);
}

/* Command handler function type */
typedef int (*cmd_handler_t)(const uint8_t *data, uint8_t len, uint8_t *resp_data, uint8_t *resp_len);

/**
 * @brief Save parameters to storage
 *
 * Write all parameters to flash storage and update header with CRC32.
 *
 * @return 0 on success, negative error code on failure
 */
static int save_parameters_to_storage(void)
{
	int ret;
	uint32_t crc32;
	size_t param_size = PARAM_TYPE_MAX * sizeof(int32_t);
	int32_t *param_array = parameter_get_array();
	/* Debug: Print first few parameter values before saving */
	printk("Debug: Saving params - First 4: %d, %d, %d, %d\r\n",
	       param_array[0], param_array[1], param_array[2], param_array[3]);
	/* Delete existing file to erase sector before writing */
	ret = storage_file_delete(STORAGE_FILE_ID_PARAMETER_SETTING, 0);
	if (ret != 0 && ret != STORAGE_ERR_NOT_FOUND) {
		printk("Warning: Failed to delete existing parameter file, ret=%d\r\n", ret);
		/* Continue anyway, write may still work */
	}
	/* Write parameter data to storage */
	ret = storage_file_write(STORAGE_FILE_ID_PARAMETER_SETTING, 0,
				 param_size, (const uint8_t *)param_array);
	if (ret != 0) {
		printk("Failed to write parameters to storage, ret=%d\r\n", ret);
		return ret;
	}
	/* Calculate CRC32 */
	crc32 = storage_calculate_crc32((const uint8_t *)param_array, param_size);
	/* Update file header with CRC32 and data length */
	ret = storage_file_update_header(STORAGE_FILE_ID_PARAMETER_SETTING,
					 param_size, crc32);
	if (ret != 0) {
		printk("Failed to update parameter file header, ret=%d\r\n", ret);
		return ret;
	}
	printk("Parameters saved to storage: %u bytes, CRC32=0x%08X\r\n",
	       (unsigned int)param_size, crc32);
	return 0;
}

/**
 * @brief Handle SAVE_PARAM command (0x0A)
 *
 * Save all parameters to flash storage.
 * No data required.
 */
static int handle_save_param(const uint8_t *data, uint8_t len, uint8_t *resp_data, uint8_t *resp_len)
{
	ARG_UNUSED(data);
	if (len != 0) {
		resp_data[0] = UART_STATUS_PARAM_ERROR;
		*resp_len = 1;
		return -1;
	}
	/* Save parameters to storage */
	int ret = save_parameters_to_storage();
	if (ret != 0) {
		resp_data[0] = UART_STATUS_WRITE_FAIL;
		*resp_len = 1;
		return -1;
	}
	resp_data[0] = UART_STATUS_SUCCESS;
	*resp_len = 1;
	return 0;
}

/**
 * @brief Handle SET_PARAM command (0x01)
 *
 * Data format: param_type(1) + value(4) = 5 bytes
 * - All parameters use the same format: param_type(1) + value(4)
 * - Channel information is encoded in param_type (0x00-0x17, 0x1A-0x21)
 * - Non-channel params: 0x18-0x19
 */
static int handle_set_param(const uint8_t *data, uint8_t len, uint8_t *resp_data, uint8_t *resp_len)
{
	if (len < 1) {
		resp_data[0] = UART_STATUS_PARAM_ERROR;
		resp_data[1] = 0x00;
		*resp_len = 2;
		return -1;
	}
	uint8_t param_type = data[0];
	
	/* Validate parameter type range */
	if (param_type >= PARAM_TYPE_MAX) {
		resp_data[0] = UART_STATUS_PARAM_ERROR;
		resp_data[1] = param_type;
		*resp_len = 2;
		return -1;
	}
	
	/* Validate data length - all parameters use 5 bytes: param_type(1) + value(4) */
	if (len != 5) {
		resp_data[0] = UART_STATUS_PARAM_ERROR;
		resp_data[1] = param_type;
		*resp_len = 2;
		return -1;
	}
	
	/* Parse value (skip param_type) */
	int32_t value;
	memcpy(&value, &data[1], 4);
	
	/* Store parameter value */
	if (parameter_set_value(param_type, value) != 0) {
		resp_data[0] = UART_STATUS_PARAM_ERROR;
		resp_data[1] = param_type;
		*resp_len = 2;
		return -1;
	}
	/* Parameters can be saved manually using SAVE_PARAM command (0x0A) */
	/* DAC output can be updated manually using UPDATE_DAC_FROM_PARAM command (0x0B) */
	
	resp_data[0] = UART_STATUS_SUCCESS;
	resp_data[1] = param_type;
	*resp_len = 2;
	return 0;
}

/**
 * @brief Handle GET_PARAM command (0x02)
 *
 * Response format: status(1) + paramType(1) + value(4) = 6 bytes
 * - Always returns 6 bytes for consistent format
 * - paramType: the requested parameter type (echoed back)
 * - value: 32-bit signed integer value
 */
static int handle_get_param(const uint8_t *data, uint8_t len, uint8_t *resp_data, uint8_t *resp_len)
{
	if (len != 1) {
		resp_data[0] = UART_STATUS_PARAM_ERROR;
		resp_data[1] = 0x00;
		resp_data[2] = 0x00;
		resp_data[3] = 0x00;
		resp_data[4] = 0x00;
		resp_data[5] = 0x00;
		*resp_len = 6;
		return -1;
	}
	uint8_t param_type = data[0];
	
	/* Validate parameter type range */
	if (param_type >= PARAM_TYPE_MAX) {
		resp_data[0] = UART_STATUS_PARAM_ERROR;
		resp_data[1] = param_type;
		resp_data[2] = 0x00;
		resp_data[3] = 0x00;
		resp_data[4] = 0x00;
		resp_data[5] = 0x00;
		*resp_len = 6;
		return -1;
	}
	
	/* Get parameter value */
	int32_t value = parameter_get_value(param_type);
	
	/* Build response: [status, paramType, value] */
	resp_data[0] = UART_STATUS_SUCCESS;
	resp_data[1] = param_type; /* Echo back the parameter type */
	memcpy(&resp_data[2], &value, 4);
	
	*resp_len = 6;
	return 0;
}

/**
 * @brief Handle FILE_START command (0x03)
 *
 * Data format: file_type(1) + file_id(1) + file_size(4) = 6 bytes
 * - file_type: 0x01=NTC表, 0x02=固件
 * - file_id: 文件ID，表示写在哪个分区（NTC表: 0-9, 固件: 0xFF)
 * - file_size: 文件总大小（字节数）
 */
static int handle_file_start(const uint8_t *data, uint8_t len, uint8_t *resp_data, uint8_t *resp_len)
{
	if (len < 6) {
		resp_data[0] = UART_STATUS_PARAM_ERROR;
		resp_data[1] = 0x00;
		resp_data[2] = 0x00;
		*resp_len = 3;
		return -1;
	}

	uint8_t file_type = data[0];
	uint8_t file_id = data[1];
	uint32_t file_size;
	memcpy(&file_size, &data[2], 4);
	if (file_type == UART_FILE_TYPE_NTC_TABLE) {
		if (file_id >= NTC_TABLE_MAX_COUNT) {
			resp_data[0] = UART_STATUS_FILE_ID_INVALID;
			resp_data[1] = file_type;
			resp_data[2] = file_id;
			*resp_len = 3;
			return -1;
		}
	}
	/* TODO: Check available storage space */
	/* TODO: Initialize storage for file transfer */
	g_protocol_ctx.file_transfer.in_progress = true;
	g_protocol_ctx.file_transfer.is_upload = false;
	g_protocol_ctx.file_transfer.file_type = file_type;
	g_protocol_ctx.file_transfer.file_id = file_id;
	g_protocol_ctx.file_transfer.file_size = file_size;
	g_protocol_ctx.file_transfer.received_size = 0;
	g_protocol_ctx.file_transfer.crc32 = 0xFFFFFFFF; /* Initialize CRC32 */
	resp_data[0] = UART_STATUS_SUCCESS;
	resp_data[1] = file_type;
	resp_data[2] = file_id;
	*resp_len = 3;
	/* Publish FILE_START message to state machine */
	struct statemachine_msg sm_msg = {
		.type = STATEMACHINE_MSG_FILE_START,
		.data.file_start.file_type = file_type,
		.data.file_start.file_id = file_id,
		.data.file_start.file_size = file_size,
	};
	storage_file_delete(file_id, file_size);
	zbus_chan_pub(&statemachine_msg_chan, &sm_msg, K_MSEC(100));
	return 0;
}

/**
 * @brief Handle FILE_DATA command (0x04)
 *
 * Data format: offset(4) + data(N bytes, max 128 bytes)
 * - offset: 从文件开始的偏移地址（字节）
 * - data: 文件数据，最大128字节
 *
 * Note: This function uses synchronous flash write, which may block for 10-100ms.
 * Since host waits for response before sending next packet, this is acceptable.
 */
static int handle_file_data(const uint8_t *data, uint8_t len, uint8_t *resp_data, uint8_t *resp_len)
{	
	if (len < 4) {
		resp_data[0] = UART_STATUS_PARAM_ERROR;
		memset(&resp_data[1], 0, 4);
		*resp_len = 5;
		return -1;
	}
	
	uint32_t offset;
	memcpy(&offset, data, 4);
	uint8_t file_data_len = len - 4;
	if (file_data_len == 0) {
		resp_data[0] = UART_STATUS_PARAM_ERROR;
		memset(&resp_data[1], 0, 4);
		*resp_len = 5;
		return -1;
	}
	if (file_data_len > 128) {
		resp_data[0] = UART_STATUS_PARAM_ERROR;
		memset(&resp_data[1], 0, 4);
		*resp_len = 5;
		return -1;
	}
	/* Check offset continuity: offset must equal received_size (no gaps allowed) */
	if (offset != g_protocol_ctx.file_transfer.received_size) {
		resp_data[0] = UART_STATUS_OFFSET_ERROR;
		memcpy(&resp_data[1], &offset, 4);
		*resp_len = 5;
		return -1;
	}
	if (offset + file_data_len > g_protocol_ctx.file_transfer.file_size) {
		resp_data[0] = UART_STATUS_OFFSET_ERROR;
		memcpy(&resp_data[1], &offset, 4);
		*resp_len = 5;
		return -1;
	}
	// printk("UART: FILE_DATA command received, offset=%d, file_data_len=%d\r\n", offset, file_data_len);
	const uint8_t *file_data = &data[4];
	int ret = 0;
	if (g_protocol_ctx.file_transfer.file_type == UART_FILE_TYPE_NTC_TABLE) {
		/* Write NTC table data to storage synchronously */
		ret = storage_file_write(g_protocol_ctx.file_transfer.file_id,
					 offset, file_data_len, file_data);
		if (ret != 0) {
			printk("UART: Failed to write NTC table data, offset=%d, len=%d, ret=%d\r\n",
			       offset, file_data_len, ret);
		} else {
			/* Update CRC32 incrementally during data reception */
			uint32_t crc_before = g_protocol_ctx.file_transfer.crc32;
			g_protocol_ctx.file_transfer.crc32 = storage_update_crc32(
				g_protocol_ctx.file_transfer.crc32, file_data, file_data_len);
			printk("UART: FILE_DATA - offset=%u, len=%u, crc_before=0x%08X, crc_after=0x%08X\r\n",
			       offset, file_data_len, crc_before, g_protocol_ctx.file_transfer.crc32);
		}
	} else if (g_protocol_ctx.file_transfer.file_type == UART_FILE_TYPE_FIRMWARE) {
		/* TODO: Write firmware data to flash/update area synchronously */
		/* ret = firmware_storage_write(offset, file_data, file_data_len); */
		// printk("UART: Writing firmware data to storage, offset=%d, file_data_len=%d\r\n", offset, file_data_len);
		ret = 0; /* Temporary: return success for testing */
	} else {
		printk("UART: Unsupported file type: 0x%02X\r\n", g_protocol_ctx.file_transfer.file_type);
		resp_data[0] = UART_STATUS_PARAM_ERROR;
		memset(&resp_data[1], 0, 4);
		*resp_len = 5;
		return -1;
	}
	if (ret != 0) {
		resp_data[0] = UART_STATUS_WRITE_FAIL;
		memcpy(&resp_data[1], &offset, 4);
		*resp_len = 5;
		return ret;
	}
	g_protocol_ctx.file_transfer.received_size = offset + file_data_len;
	printk("UART: FILE_DATA - received_size=%u, file_size=%u\r\n",
	       g_protocol_ctx.file_transfer.received_size,
	       g_protocol_ctx.file_transfer.file_size);
	resp_data[0] = UART_STATUS_SUCCESS;
	memcpy(&resp_data[1], &offset, 4);
	*resp_len = 5;
	return 0;
}

/**
 * @brief Handle FILE_END command (0x05)
 *
 * Data format: checksum(1, optional)
 * - Verifies file transfer completeness
 * - Finalizes storage if needed
 */
static int handle_file_end(const uint8_t *data, uint8_t len, uint8_t *resp_data, uint8_t *resp_len)
{
	ARG_UNUSED(data);
	ARG_UNUSED(len);
	if (!g_protocol_ctx.file_transfer.in_progress) {
		resp_data[0] = UART_STATUS_PARAM_ERROR;
		resp_data[1] = 0x00;
		*resp_len = 2;
		return -1;
	}
	if (g_protocol_ctx.file_transfer.received_size != g_protocol_ctx.file_transfer.file_size) {
		g_protocol_ctx.file_transfer.in_progress = false;
		resp_data[0] = UART_STATUS_TRANSFER_INCOMPLETE;
		resp_data[1] = 0x00;
		*resp_len = 2;
		return -1;
	}
	int ret = 0;
	if (g_protocol_ctx.file_transfer.file_type == UART_FILE_TYPE_NTC_TABLE) {
		/* Finalize NTC table storage (update header with CRC32 and data_length) */
		uint8_t file_id = g_protocol_ctx.file_transfer.file_id;
		uint32_t file_size = g_protocol_ctx.file_transfer.file_size;
		/* Use pre-calculated CRC32 (finalize by inverting) */
		uint32_t final_crc32 = ~g_protocol_ctx.file_transfer.crc32;
		printk("UART: FILE_END - crc32 before invert=0x%08X, final_crc32=0x%08X, file_size=%u\r\n",
		       g_protocol_ctx.file_transfer.crc32, final_crc32, file_size);
		ret = storage_file_update_header(file_id, file_size, final_crc32);
		if (ret != 0) {
			printk("UART: Failed to update NTC table header, file_id=%d, size=%d, ret=%d\r\n",
			       file_id, file_size, ret);
		} else {
			printk("UART: NTC table saved successfully, file_id=%d, size=%d, crc32=0x%08X\r\n",
			       file_id, file_size, final_crc32);
			/* Reload NTC table for all channels using this table */
			ntc_table_reload_by_table_id(file_id);
		}
	} else if (g_protocol_ctx.file_transfer.file_type == UART_FILE_TYPE_FIRMWARE) {
		/* TODO: Finalize firmware storage (validate, prepare for update, etc.) */
		/* ret = firmware_storage_finalize(); */
		ret = 0; /* Temporary: return success for testing */
	}
	if (ret != 0) {
		g_protocol_ctx.file_transfer.in_progress = false;
		resp_data[0] = UART_STATUS_WRITE_FAIL;
		resp_data[1] = 0x00;
		*resp_len = 2;
		return ret;
	}
	g_protocol_ctx.file_transfer.in_progress = false;
	resp_data[0] = UART_STATUS_SUCCESS;
	resp_data[1] = 0x00;
	*resp_len = 2;
	/* Publish FILE_END message to state machine */
	struct statemachine_msg sm_msg = {
		.type = STATEMACHINE_MSG_FILE_END,
	};
	zbus_chan_pub(&statemachine_msg_chan, &sm_msg, K_MSEC(100));
	return 0;
}

/**
 * @brief Handle SET_DAC_RAW_VOLTAGE command (0x06)
 *
 * Data format: va(2) + vb(2) + vc(2) + vd(2) = 8 bytes
 * Each voltage value is uint16_t (little-endian)
 */
static int handle_set_dac_raw_voltage(const uint8_t *data, uint8_t len, uint8_t *resp_data, uint8_t *resp_len)
{
	/* Expected length: 4 channels * 2 bytes = 8 bytes */
	if (len != 8) {
		resp_data[0] = UART_STATUS_PARAM_ERROR;
		*resp_len = 1;
		return -1;
	}
	/* Parse voltage values (little-endian) */
	uint16_t va, vb, vc, vd;
	memcpy(&va, &data[0], 2);
	memcpy(&vb, &data[2], 2);
	memcpy(&vc, &data[4], 2);
	memcpy(&vd, &data[6], 2);
	/* Build and publish MCP4728_UPDATE_ALL message */
	struct mcp4728_update_msg update_msg = {
		.type = MCP4728_UPDATE_ALL,
		.data.all = {
			.va = va,
			.vb = vb,
			.vc = vc,
			.vd = vd
		}
	};
	int ret = zbus_chan_pub(&mcp4728_update_chan, &update_msg, K_MSEC(100));
	if (ret != 0) {
		resp_data[0] = UART_STATUS_PARAM_ERROR;
		*resp_len = 1;
		return -1;
	}
	resp_data[0] = UART_STATUS_SUCCESS;
	*resp_len = 1;
	return 0;
}

/**
 * @brief Handle GET_NTC_TABLE_START command (0x07)
 *
 * Data format: file_id(1) = 1 byte
 * - file_id: NTC table ID (0-9)
 *
 * Response format: status(1) + file_id(1) + file_size(4) = 6 bytes
 */
static int handle_get_ntc_table_start(const uint8_t *data, uint8_t len, uint8_t *resp_data, uint8_t *resp_len)
{
	if (len < 1) {
		resp_data[0] = UART_STATUS_PARAM_ERROR;
		resp_data[1] = 0xFF;
		uint32_t zero = 0;
		memcpy(&resp_data[2], &zero, 4);
		*resp_len = 6;
		return -1;
	}
	uint8_t file_id = data[0];
	if (file_id >= NTC_TABLE_MAX_COUNT) {
		resp_data[0] = UART_STATUS_FILE_ID_INVALID;
		resp_data[1] = file_id;
		uint32_t zero = 0;
		memcpy(&resp_data[2], &zero, 4);
		*resp_len = 6;
		return -1;
	}
	/* Try to get NTC table from RAM first (check if any channel is using it) */
	struct storage_file_header header;
	int ret = storage_file_read_header(file_id, &header);
	if (ret != 0 || header.magic != STORAGE_FILE_MAGIC) {
		resp_data[0] = UART_STATUS_FILE_ID_INVALID;
		resp_data[1] = file_id;
		uint32_t zero = 0;
		memcpy(&resp_data[2], &zero, 4);
		*resp_len = 6;
		return -1;
	}
	/* Initialize read transfer context */
	g_protocol_ctx.file_transfer.in_progress = true;
	g_protocol_ctx.file_transfer.is_upload = true;
	g_protocol_ctx.file_transfer.file_type = UART_FILE_TYPE_NTC_TABLE;
	g_protocol_ctx.file_transfer.file_id = file_id;
	g_protocol_ctx.file_transfer.file_size = header.data_length;
	g_protocol_ctx.file_transfer.received_size = 0;
	resp_data[0] = UART_STATUS_SUCCESS;
	resp_data[1] = file_id;
	/* Convert uint16_t data_length to uint32_t for transmission */
	uint32_t file_size_32 = (uint32_t)header.data_length;
	memcpy(&resp_data[2], &file_size_32, 4);
	*resp_len = 6;
	printk("UART: GET_NTC_TABLE_START - file_id=%d, file_size=%u (0x%04X), resp_len=%d\r\n",
	       file_id, header.data_length, header.data_length, *resp_len);
	/* Publish FILE_READ_START message to state machine */
	struct statemachine_msg sm_msg = {
		.type = STATEMACHINE_MSG_FILE_READ_START,
		.data.file_start.file_type = UART_FILE_TYPE_NTC_TABLE,
		.data.file_start.file_id = file_id,
		.data.file_start.file_size = header.data_length,
	};
	zbus_chan_pub(&statemachine_msg_chan, &sm_msg, K_MSEC(100));
	return 0;
}

/**
 * @brief Handle GET_NTC_TABLE_DATA command (0x08)
 *
 * Data format: offset(4) + length(1) = 5 bytes
 * - offset: Offset from file start (excluding header), in bytes
 * - length: Number of bytes to read (max 200 to fit in response)
 *
 * Response format: status(1) + file_id(1) + offset(4) + data_length(1) + data(N) = 7+N bytes
 * Note: Reuses g_resp_data buffer to avoid stack allocation
 */
static int handle_get_ntc_table_data(const uint8_t *data, uint8_t len, uint8_t *resp_data, uint8_t *resp_len)
{
	if (len < 5) {
		resp_data[0] = UART_STATUS_PARAM_ERROR;
		*resp_len = 1;
		return -1;
	}
	if (!g_protocol_ctx.file_transfer.in_progress ||
	    !g_protocol_ctx.file_transfer.is_upload ||
	    g_protocol_ctx.file_transfer.file_type != UART_FILE_TYPE_NTC_TABLE) {
		resp_data[0] = UART_STATUS_PARAM_ERROR;
		*resp_len = 1;
		return -1;
	}
	uint32_t offset;
	uint8_t request_length;
	memcpy(&offset, &data[0], 4);
	request_length = data[4];
	/* Limit request length to fit in response (max 200 bytes to leave room for header) */
	if (request_length > 200) {
		request_length = 200;
	}
	/* Check offset range */
	if (offset >= g_protocol_ctx.file_transfer.file_size) {
		resp_data[0] = UART_STATUS_OFFSET_ERROR;
		memcpy(&resp_data[1], &offset, 4);
		*resp_len = 5;
		return -1;
	}
	/* Calculate actual read length */
	uint8_t actual_length = request_length;
	if (offset + actual_length > g_protocol_ctx.file_transfer.file_size) {
		actual_length = g_protocol_ctx.file_transfer.file_size - offset;
	}
	/* Try to read from RAM first (check if any channel has this table loaded) */
	uint8_t file_id = g_protocol_ctx.file_transfer.file_id;
	const uint8_t *ntc_data = NULL;
	for (uint8_t ch = 0; ch < NTC_CHANNEL_COUNT; ch++) {
		if (ntc_table_get_loaded_index(ch) == file_id) {
			ntc_data = ntc_table_get_data(ch);
			if (ntc_data != NULL) {
				break;
			}
		}
	}
	/* Build response header first */
	resp_data[0] = UART_STATUS_SUCCESS;
	resp_data[1] = file_id;
	memcpy(&resp_data[2], &offset, 4);
	resp_data[6] = actual_length;
	/* Copy data directly to response buffer (reuse g_resp_data) */
	if (ntc_data != NULL) {
		/* Data from RAM, copy from channel buffer */
		memcpy(&resp_data[7], &ntc_data[offset], actual_length);
	} else {
		/* Data from Flash, read directly into response buffer */
		int ret = storage_file_read_data(file_id, &resp_data[7], actual_length);
		if (ret != 0) {
			resp_data[0] = UART_STATUS_WRITE_FAIL;
			memcpy(&resp_data[1], &offset, 4);
			*resp_len = 5;
			return -1;
		}
	}
	*resp_len = 7 + actual_length;
	return 0;
}

/**
 * @brief Handle GET_NTC_TABLE_END command (0x09)
 *
 * Data format: (empty)
 *
 * Response format: status(1) + file_id(1) = 2 bytes
 */
static int handle_get_ntc_table_end(const uint8_t *data, uint8_t len, uint8_t *resp_data, uint8_t *resp_len)
{
	ARG_UNUSED(data);
	ARG_UNUSED(len);
	if (!g_protocol_ctx.file_transfer.in_progress ||
	    !g_protocol_ctx.file_transfer.is_upload ||
	    g_protocol_ctx.file_transfer.file_type != UART_FILE_TYPE_NTC_TABLE) {
		resp_data[0] = UART_STATUS_PARAM_ERROR;
		resp_data[1] = 0xFF;
		*resp_len = 2;
		return -1;
	}
	uint8_t file_id = g_protocol_ctx.file_transfer.file_id;
	g_protocol_ctx.file_transfer.in_progress = false;
	resp_data[0] = UART_STATUS_SUCCESS;
	resp_data[1] = file_id;
	*resp_len = 2;
	/* Publish FILE_READ_END message to state machine */
	struct statemachine_msg sm_msg = {
		.type = STATEMACHINE_MSG_FILE_READ_END,
	};
	zbus_chan_pub(&statemachine_msg_chan, &sm_msg, K_MSEC(100));
	return 0;
}

/**
 * @brief Handle UPDATE_DAC_FROM_PARAM command (0x0B)
 *
 * This command updates all 4 DAC channels based on current parameter values.
 * It reads temperature, resistance, reference voltage, and NTC table index
 * for each channel and calculates the appropriate DAC output.
 *
 * Data format: (empty) = 0 bytes
 *   - Always updates all 4 channels (0x0F)
 *
 * Response format: status(1) = 1 byte
 */
static int handle_update_dac_from_param(const uint8_t *data, uint8_t len, uint8_t *resp_data, uint8_t *resp_len)
{
	ARG_UNUSED(data);
	if (len != 0) {
		resp_data[0] = UART_STATUS_PARAM_ERROR;
		*resp_len = 1;
		return -1;
	}
	/* Always update all 4 channels */
	uint8_t channel_mask = 0x0F;
	/* Publish update message to ZBus */
	struct mcp4728_update_msg update_msg = {
		.type = MCP4728_UPDATE_FROM_PARAM,
		.data.channel_mask = channel_mask
	};
	int ret = zbus_chan_pub(&mcp4728_update_chan, &update_msg, K_MSEC(100));
	if (ret != 0) {
		printk("UART: Failed to publish DAC update message, ret=%d\r\n", ret);
		resp_data[0] = UART_STATUS_WRITE_FAIL;
		*resp_len = 1;
		return -1;
	}
	resp_data[0] = UART_STATUS_SUCCESS;
	*resp_len = 1;
	return 0;
}

/**
 * @brief Command handler table
 */
static const struct {
	uint8_t cmd;
	cmd_handler_t handler;
} cmd_table[] = {
	{ UART_CMD_SET_PARAM, handle_set_param },
	{ UART_CMD_GET_PARAM, handle_get_param },
	{ UART_CMD_FILE_START, handle_file_start },
	{ UART_CMD_FILE_DATA, handle_file_data },
	{ UART_CMD_FILE_END, handle_file_end },
	{ UART_CMD_SET_DAC_RAW_VOLTAGE, handle_set_dac_raw_voltage },
	{ UART_CMD_GET_NTC_TABLE_START, handle_get_ntc_table_start },
	{ UART_CMD_GET_NTC_TABLE_DATA, handle_get_ntc_table_data },
	{ UART_CMD_GET_NTC_TABLE_END, handle_get_ntc_table_end },
	{ UART_CMD_SAVE_PARAM, handle_save_param },
	{ UART_CMD_UPDATE_DAC_FROM_PARAM, handle_update_dac_from_param },
};

/**
 * @brief Process complete frame
 */
static void process_complete_frame(struct uart_frame *frame)
{
	if (!validate_frame_checksum(frame)) {
		printk("UART: Frame checksum check failed\r\n");
		return;
	}
	uint8_t resp_len = 0;
	int ret = -1;
	for (size_t i = 0; i < ARRAY_SIZE(cmd_table); i++) {
		if (cmd_table[i].cmd == frame->cmd) {
			// printk("UART: Processing cmd=0x%02X\r\n", frame->cmd);
			ret = cmd_table[i].handler(frame->data, frame->data_len, g_resp_data, &resp_len);
			if (ret == 0 && resp_len > 0) {
				uint8_t resp_cmd = frame->cmd | 0x80;
				printk("UART: Sending response cmd=0x%02X, data_len=%d\r\n", resp_cmd, resp_len);
				uart_protocol_send_response(resp_cmd, g_resp_data, resp_len);
				/* Yield CPU after sending response to allow higher priority threads */
				k_yield();
			}
			return;
		}
	}
	printk("UART: Unsupported command: 0x%02X\r\n", frame->cmd);
	uint8_t err_resp[1] = { UART_STATUS_CMD_UNSUPPORTED };
	uart_protocol_send_response(frame->cmd | 0x80, err_resp, 1);
}

/**
 * @brief Protocol processing thread
 *
 * Low priority polling thread that periodically checks ring buffer for data.
 * This approach avoids frequent task switching and allows ISR to efficiently
 * fill the ring buffer without signaling overhead.
 */
static void uart_protocol_thread_func(void *arg1, void *arg2, void *arg3)
{
	ARG_UNUSED(arg1);
	ARG_UNUSED(arg2);
	ARG_UNUSED(arg3);
	uint8_t byte;
	uint32_t bytes_read;
	struct uart_protocol_context *ctx = &g_protocol_ctx;
	
	printk("UART protocol thread started\r\n");
	
	while (1) {
		/* Poll ring buffer with small delay to allow other tasks to run */
		/* This gives ISR time to fill the ring buffer */
		k_sleep(K_MSEC(1));  /* 1ms polling interval */
		
		/* Process all available bytes from ring buffer */
		while (ring_buf_size_get(&uart_rx_ringbuf) > 0) {
			bytes_read = ring_buf_get(&uart_rx_ringbuf, &byte, 1);
			if (bytes_read > 0) {
				uart_protocol_process_byte(byte);
				if (ctx->state == FRAME_STATE_COMPLETE) {
					// printk("UART: Frame complete, cmd=0x%02X, len=%d\r\n",
					//        ctx->rx_frame.cmd, ctx->rx_frame.data_len);
					process_complete_frame(&ctx->rx_frame);
					// printk("UART: Frame processed\r\n");
					ctx->state = FRAME_STATE_WAIT_HEADER_1;
					ctx->rx_count = 0;
				}
			}
		}
		uart_protocol_timeout_check();
	}
}

/**
 * @brief Initialize UART protocol module
 */
int uart_protocol_init(const struct device *dev)
{
	if (dev == NULL) {
		/* Try to get USART1 */
		uart_dev = DEVICE_DT_GET(DT_NODELABEL(usart1));
		if (!device_is_ready(uart_dev)) {
			printk("UART: Device (USART1) not ready\r\n");
			return -ENODEV;
		}
	} else {
		uart_dev = dev;
		if (!device_is_ready(uart_dev)) {
			printk("UART: Device not ready\r\n");
			return -ENODEV;
		}
	}
	/* Initialize ring buffer */
	ring_buf_init(&uart_rx_ringbuf, ARRAY_SIZE(uart_rx_ringbuf_data), uart_rx_ringbuf_data);
	/* Use IRQ API for RX only - TX is used for printk output via polling */
	uart_irq_callback_user_data_set(uart_dev, uart_irq_callback_handler, NULL);
	uart_irq_rx_enable(uart_dev);
	/* TX interrupt disabled - protocol responses use polling, printk uses console */
	memset(&g_protocol_ctx, 0, sizeof(g_protocol_ctx));
	g_protocol_ctx.state = FRAME_STATE_WAIT_HEADER_1;
	g_protocol_ctx.file_transfer.in_progress = false;
	k_thread_create(&uart_protocol_thread,
			uart_protocol_thread_stack,
			K_THREAD_STACK_SIZEOF(uart_protocol_thread_stack),
			uart_protocol_thread_func,
			NULL, NULL, NULL,
			UART_PROTOCOL_THREAD_PRIORITY,
			0, K_NO_WAIT);
	k_thread_name_set(&uart_protocol_thread, "uart_protocol");
	printk("UART: Protocol initialized\r\n");
	return 0;
}

/**
 * @brief Get protocol context (for testing)
 */
struct uart_protocol_context *uart_protocol_get_context(void)
{
	return &g_protocol_ctx;
}


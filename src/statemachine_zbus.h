/**
 * @file statemachine_zbus.h
 * @brief ZBus message definitions for state machine
 */

#ifndef _STATEMACHINE_ZBUS_H_
#define _STATEMACHINE_ZBUS_H_

#include <stdint.h>
#include <zephyr/zbus/zbus.h>
#include "input.h"

/* State machine message types */
enum statemachine_msg_type {
	STATEMACHINE_MSG_KEY,          /* Key input message */
	STATEMACHINE_MSG_ENCODER,      /* Encoder input message */
	STATEMACHINE_MSG_FILE_START,   /* File upgrade start (download) */
	STATEMACHINE_MSG_FILE_END,     /* File upgrade end (success) */
	STATEMACHINE_MSG_FILE_FAILED,  /* File upgrade failed */
	STATEMACHINE_MSG_FILE_READ_START,  /* File read start (upload) */
	STATEMACHINE_MSG_FILE_READ_END,    /* File read end (upload complete) */
};

/* State machine message structure */
struct statemachine_msg {
	enum statemachine_msg_type type;
	union {
		struct {
			uint8_t code;
			enum key_event_type event;
			uint8_t repeat;
		} key;
		struct {
			struct sensor_value angle;
		} encoder;
		struct {
			uint8_t file_type;
			uint8_t file_id;
			uint32_t file_size;
		} file_start;
	} data;
};

/* ZBus channel declaration */
ZBUS_CHAN_DECLARE(statemachine_msg_chan);

#endif /* _STATEMACHINE_ZBUS_H_ */


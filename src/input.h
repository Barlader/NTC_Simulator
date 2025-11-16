#ifndef _INPUT_H_
#define _INPUT_H_

#include <stdint.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/sensor.h>

/* Input message types */
enum input_type {
	INPUT_TYPE_KEY = 0,
	INPUT_TYPE_ENCODER,
	INPUT_TYPE_MAX
};

/* Key event types */
enum key_event_type {
	KEY_EVENT_PRESS_DOWN = 0,
	KEY_EVENT_PRESS_UP,
	KEY_EVENT_PRESS_REPEAT,
	KEY_EVENT_SINGLE_CLICK,
	KEY_EVENT_DOUBLE_CLICK,
	KEY_EVENT_LONG_START,
	KEY_EVENT_LONG_HOLD,
	KEY_EVENT_MAX
};

/* Key message data */
struct key_data {
	uint8_t code;
	enum key_event_type event;
	uint8_t repeat;
};

/* Encoder message data */
struct encoder_data {
	struct sensor_value angle;
};

/* Unified input message structure */
struct input_message {
	enum input_type type;
	union {
		struct key_data key;
		struct encoder_data encoder;
	} data;
};

/**
 * @brief Get the input message queue
 * @return Pointer to the input message queue
 */
struct k_msgq *input_msgq(void);

#endif /* _INPUT_H_ */


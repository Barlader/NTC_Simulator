/**
 * @file statemachine_zbus.c
 * @brief ZBus channel definition for state machine
 */

#include "statemachine_zbus.h"

/* Forward declaration of subscriber (defined in statemachine_task.c) */
extern const struct zbus_observer statemachine_sub;

/* ZBus channel definition */
ZBUS_CHAN_DEFINE(
	statemachine_msg_chan,
	struct statemachine_msg,
	NULL,
	NULL,
	ZBUS_OBSERVERS(statemachine_sub),
	ZBUS_MSG_INIT(0)
);


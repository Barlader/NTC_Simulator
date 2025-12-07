/**
 * @file mcp4728_zbus.c
 * @brief ZBus channel definition for MCP4728 control
 */

#include "mcp4728_zbus.h"

/* Forward declaration of subscriber (defined in mcp4728_task.c) */
extern const struct zbus_observer mcp4728_sub;

/* ZBus channel definition */
ZBUS_CHAN_DEFINE(
	mcp4728_update_chan,
	struct mcp4728_update_msg,
	NULL,
	NULL,
	ZBUS_OBSERVERS(mcp4728_sub),
	ZBUS_MSG_INIT(0)
);


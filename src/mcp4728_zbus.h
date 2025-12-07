/**
 * @file mcp4728_zbus.h
 * @brief ZBus message definitions for MCP4728 control
 */

#ifndef _MCP4728_ZBUS_H_
#define _MCP4728_ZBUS_H_

#include <stdint.h>
#include <zephyr/zbus/zbus.h>

/* MCP4728 update command types */
enum mcp4728_update_type {
	MCP4728_UPDATE_CHANNEL,     /* Update single channel */
	MCP4728_UPDATE_ALL,         /* Update all channels */
	MCP4728_UPDATE_FROM_PARAM,  /* Update from parameter values */
};

/* MCP4728 update message structure */
struct mcp4728_update_msg {
	enum mcp4728_update_type type;
	union {
		struct {
			uint8_t channel;
			uint16_t value;
		} channel;
		struct {
			uint16_t va;
			uint16_t vb;
			uint16_t vc;
			uint16_t vd;
		} all;
		uint8_t channel_mask;  /* Bitmask for which channels to update */
	} data;
};

/* ZBus channel declaration */
ZBUS_CHAN_DECLARE(mcp4728_update_chan);

#endif /* _MCP4728_ZBUS_H_ */


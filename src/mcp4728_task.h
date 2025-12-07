/**
 * @file mcp4728_task.h
 * @brief MCP4728 control task using ZBus
 */

#ifndef _MCP4728_TASK_H_
#define _MCP4728_TASK_H_

/**
 * @brief Initialize and start MCP4728 control task
 *
 * This function creates a task that subscribes to MCP4728 update messages
 * via ZBus and updates the DAC outputs accordingly.
 *
 * @return 0 on success, negative error code on failure
 */
int mcp4728_task_init(void);

#endif /* _MCP4728_TASK_H_ */


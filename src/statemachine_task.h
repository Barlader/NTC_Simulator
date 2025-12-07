/**
 * @file statemachine_task.h
 * @brief State machine task using SMF and ZBus
 */

#ifndef _STATEMACHINE_TASK_H_
#define _STATEMACHINE_TASK_H_

/**
 * @brief Initialize and start state machine task
 *
 * This function creates a task that subscribes to state machine messages
 * via ZBus and handles state transitions using SMF framework.
 *
 * @return 0 on success, negative error code on failure
 */
int statemachine_task_init(void);

#endif /* _STATEMACHINE_TASK_H_ */


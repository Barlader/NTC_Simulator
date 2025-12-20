/**
 * @file statemachine_task.c
 * @brief State machine task implementation using SMF and ZBus
 */

#include "statemachine_task.h"
#include "statemachine_zbus.h"
#include "input.h"

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/zbus/zbus.h>
#include <zephyr/smf.h>

/* State machine states - flat state machine, no hierarchy */
enum sm_states {
	STATE_IDLE,
	STATE_FILE_UPGRADE,      /* Download file */
	STATE_FILE_UPLOAD,       /* Upload file (read) */
	STATE_UPGRADE_FAILED,
};

/* Task stack and thread */
#define STATEMACHINE_TASK_STACK_SIZE 1024
#define STATEMACHINE_TASK_PRIORITY K_PRIO_PREEMPT(6)

K_THREAD_STACK_DEFINE(statemachine_task_stack, STATEMACHINE_TASK_STACK_SIZE);
static struct k_thread statemachine_task_thread;

/* User defined object containing SMF context and state data */
struct sm_object {
	/* This must be first - SMF requirement */
	struct smf_ctx ctx;
	/* Current message being processed */
	struct statemachine_msg msg;
	/* Upgrade timeout timer */
	struct k_timer upgrade_timeout_timer;
	/* Failed display timeout timer */
	struct k_timer failed_display_timer;
};

static struct sm_object sm_obj;

/* Forward declaration of state table */
static const struct smf_state sm_states[];

/* ZBus message subscriber */
ZBUS_MSG_SUBSCRIBER_DEFINE(statemachine_sub);

/**
 * @brief Upgrade timeout timer callback
 */
static void upgrade_timeout_handler(struct k_timer *timer)
{
	ARG_UNUSED(timer);
	struct statemachine_msg msg = {
		.type = STATEMACHINE_MSG_FILE_FAILED,
	};
	zbus_chan_pub(&statemachine_msg_chan, &msg, K_NO_WAIT);
}

/**
 * @brief Failed display timeout timer callback
 */
static void failed_display_timeout_handler(struct k_timer *timer)
{
	ARG_UNUSED(timer);
	struct sm_object *s = CONTAINER_OF(timer, struct sm_object, failed_display_timer);
	/* Transition back to IDLE state */
	smf_set_state(&s->ctx, &sm_states[STATE_IDLE]);
	printk("StateMachine: Back to IDLE state\r\n");
}

/**
 * @brief IDLE state entry function
 */
static void idle_entry(void *obj)
{
	ARG_UNUSED(obj);
	printk("StateMachine: Enter IDLE state\r\n");
}

/**
 * @brief IDLE state run function
 */
static enum smf_state_result idle_run(void *obj)
{
	struct sm_object *s = (struct sm_object *)obj;
	switch (s->msg.type) {
	case STATEMACHINE_MSG_KEY:
		printk("StateMachine: Key event in IDLE - code=%u event=%u\r\n",
		       s->msg.data.key.code, s->msg.data.key.event);
		/* TODO: Handle key events in IDLE state */
		break;
	case STATEMACHINE_MSG_ENCODER:
		printk("StateMachine: Encoder event in IDLE - angle=%d.%06d degrees\r\n",
		       s->msg.data.encoder.angle.val1,
		       s->msg.data.encoder.angle.val2);
		/* TODO: Handle encoder events in IDLE state */
		break;
	case STATEMACHINE_MSG_FILE_START:
		smf_set_state(&s->ctx, &sm_states[STATE_FILE_UPGRADE]);
		break;
	case STATEMACHINE_MSG_FILE_READ_START:
		smf_set_state(&s->ctx, &sm_states[STATE_FILE_UPLOAD]);
		break;
	default:
		break;
	}
	return SMF_EVENT_HANDLED;
}

/**
 * @brief FILE_UPGRADE state entry function
 */
static void file_upgrade_entry(void *obj)
{
	struct sm_object *s = (struct sm_object *)obj;
	printk("StateMachine: Enter FILE_UPGRADE state - type=%u id=%u size=%u\r\n",
	       s->msg.data.file_start.file_type,
	       s->msg.data.file_start.file_id,
	       s->msg.data.file_start.file_size);
	/* Start 1 minute upgrade timeout timer */
	k_timer_start(&s->upgrade_timeout_timer, K_MINUTES(1), K_NO_WAIT);
}

/**
 * @brief FILE_UPGRADE state exit function
 */
static void file_upgrade_exit(void *obj)
{
	struct sm_object *s = (struct sm_object *)obj;
	/* Stop upgrade timeout timer */
	k_timer_stop(&s->upgrade_timeout_timer);
}

/**
 * @brief FILE_UPGRADE state run function
 */
static enum smf_state_result file_upgrade_run(void *obj)
{
	struct sm_object *s = (struct sm_object *)obj;
	switch (s->msg.type) {
	case STATEMACHINE_MSG_KEY:
		/* Ignore key messages during upgrade */
		break;
	case STATEMACHINE_MSG_FILE_END:
		smf_set_state(&s->ctx, &sm_states[STATE_IDLE]);
		printk("StateMachine: Upgrade completed, back to IDLE state\r\n");
		break;
	case STATEMACHINE_MSG_FILE_FAILED:
		smf_set_state(&s->ctx, &sm_states[STATE_UPGRADE_FAILED]);
		break;
	default:
		break;
	}
	return SMF_EVENT_HANDLED;
}

/**
 * @brief FILE_UPLOAD state entry function
 */
static void file_upload_entry(void *obj)
{
	struct sm_object *s = (struct sm_object *)obj;
	printk("StateMachine: Enter FILE_UPLOAD state - type=%u id=%u size=%u\r\n",
	       s->msg.data.file_start.file_type,
	       s->msg.data.file_start.file_id,
	       s->msg.data.file_start.file_size);
	/* Start 1 minute upload timeout timer */
	k_timer_start(&s->upgrade_timeout_timer, K_MINUTES(1), K_NO_WAIT);
}

/**
 * @brief FILE_UPLOAD state exit function
 */
static void file_upload_exit(void *obj)
{
	struct sm_object *s = (struct sm_object *)obj;
	/* Stop upload timeout timer */
	k_timer_stop(&s->upgrade_timeout_timer);
}

/**
 * @brief FILE_UPLOAD state run function
 */
static enum smf_state_result file_upload_run(void *obj)
{
	struct sm_object *s = (struct sm_object *)obj;
	switch (s->msg.type) {
	case STATEMACHINE_MSG_KEY:
		/* Ignore key messages during upload */
		break;
	case STATEMACHINE_MSG_FILE_READ_END:
		smf_set_state(&s->ctx, &sm_states[STATE_IDLE]);
		printk("StateMachine: Upload completed, back to IDLE state\r\n");
		break;
	case STATEMACHINE_MSG_FILE_FAILED:
		smf_set_state(&s->ctx, &sm_states[STATE_UPGRADE_FAILED]);
		break;
	default:
		break;
	}
	return SMF_EVENT_HANDLED;
}

/**
 * @brief UPGRADE_FAILED state entry function
 */
static void upgrade_failed_entry(void *obj)
{
	struct sm_object *s = (struct sm_object *)obj;
	printk("StateMachine: Upgrade failed, showing error for 3s\r\n");
	/* TODO: Display upgrade failed message on LCD */
	/* Start 3 second failed display timer */
	k_timer_start(&s->failed_display_timer, K_MSEC(3000), K_NO_WAIT);
}

/**
 * @brief UPGRADE_FAILED state run function
 */
static enum smf_state_result upgrade_failed_run(void *obj)
{
	ARG_UNUSED(obj);
	/* Wait for timer to expire, timer callback will transition to IDLE */
	return SMF_EVENT_HANDLED;
}

/* State table definition - flat state machine, no parent/initial states */
/* clang-format off */
static const struct smf_state sm_states[] = {
	[STATE_IDLE] = SMF_CREATE_STATE(
		idle_entry,      /* entry function */
		idle_run,        /* run function */
		NULL,            /* exit function */
		NULL,            /* parent state - not used in flat SM */
		NULL             /* initial transition - not used in flat SM */
	),
	[STATE_FILE_UPGRADE] = SMF_CREATE_STATE(
		file_upgrade_entry,
		file_upgrade_run,
		file_upgrade_exit,
		NULL,            /* no parent */
		NULL             /* no initial transition */
	),
	[STATE_FILE_UPLOAD] = SMF_CREATE_STATE(
		file_upload_entry,
		file_upload_run,
		file_upload_exit,
		NULL,            /* no parent */
		NULL             /* no initial transition */
	),
	[STATE_UPGRADE_FAILED] = SMF_CREATE_STATE(
		upgrade_failed_entry,
		upgrade_failed_run,
		NULL,
		NULL,            /* no parent */
		NULL             /* no initial transition */
	),
};
/* clang-format on */

/**
 * @brief State machine task main loop
 */
static void statemachine_task_handler(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);
	const struct zbus_channel *chan;
	int ret;
	printk("StateMachine task started\r\n");
	/* Initialize state machine to IDLE state */
	smf_set_initial(SMF_CTX(&sm_obj), &sm_states[STATE_IDLE]);
	while (1) {
		ret = zbus_sub_wait_msg(&statemachine_sub, &chan, &sm_obj.msg, K_FOREVER);
		if (ret != 0) {
			printk("StateMachine: zbus_sub_wait_msg failed: %d\r\n", ret);
			continue;
		}
		if (chan != &statemachine_msg_chan) {
			continue;
		}
		/* Run state machine with received message */
		int sm_ret = smf_run_state(SMF_CTX(&sm_obj));
		if (sm_ret != 0) {
			/* State machine was terminated if a non-zero value is returned */
			printk("StateMachine: State machine terminated with value: %d\r\n", sm_ret);
			break;
		}
	}
}

/**
 * @brief Initialize and start state machine task
 */
int statemachine_task_init(void)
{
	/* Initialize timers */
	k_timer_init(&sm_obj.upgrade_timeout_timer,
		     upgrade_timeout_handler, NULL);
	k_timer_init(&sm_obj.failed_display_timer,
		     failed_display_timeout_handler, NULL);
	/* Create task thread */
	k_thread_create(&statemachine_task_thread,
			statemachine_task_stack,
			K_THREAD_STACK_SIZEOF(statemachine_task_stack),
			statemachine_task_handler,
			NULL, NULL, NULL,
			STATEMACHINE_TASK_PRIORITY,
			0, K_NO_WAIT);
	k_thread_name_set(&statemachine_task_thread, "statemachine");
	printk("StateMachine task initialized\r\n");
	return 0;
}


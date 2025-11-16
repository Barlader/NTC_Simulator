#include "input.h"

#include <zephyr/kernel.h>

K_MSGQ_DEFINE(input_events_msgq, sizeof(struct input_message), 16, 4);

struct k_msgq *input_msgq(void)
{
	return &input_events_msgq;
}


#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/devicetree.h>
#include <zephyr/zbus/zbus.h>

#include "multi_button.h"
#include "key.h"
#include "statemachine_zbus.h"

#define KEY_COUNT 5

static Button key_buttons[KEY_COUNT];

#define KEY_GPIO_SPEC(idx, node) \
	[idx] = GPIO_DT_SPEC_GET(DT_NODELABEL(node), gpios)

static const struct gpio_dt_spec key_gpio_specs[KEY_COUNT] = {
	KEY_GPIO_SPEC(0, key0),
	KEY_GPIO_SPEC(1, key1),
	KEY_GPIO_SPEC(2, key2),
	KEY_GPIO_SPEC(3, key3),
	KEY_GPIO_SPEC(4, key4),
};

static void key_button_tick_work_handler(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(key_button_tick_work, key_button_tick_work_handler);

static uint8_t key_button_level(uint8_t button_id)
{
	if (button_id >= KEY_COUNT) {
		return 0U;
	}

	int val = gpio_pin_get_raw(key_gpio_specs[button_id].port, key_gpio_specs[button_id].pin);
	return val != 0U ? 1U : 0U;
}

static void key_emit_event(Button *btn, enum key_event_type event)
{
	if (btn == NULL || event >= KEY_EVENT_MAX) {
		return;
	}

	struct statemachine_msg msg = {
		.type = STATEMACHINE_MSG_KEY,
		.data.key = {
			.code = btn->button_id,
			.event = event,
			.repeat = button_get_repeat_count(btn),
		}
	};

	(void)zbus_chan_pub(&statemachine_msg_chan, &msg, K_MSEC(100));
}

static void key_press_up_cb(Button *btn)
{
	key_emit_event(btn, KEY_EVENT_PRESS_UP);
}

static void key_attach_callbacks(Button *btn)
{
	button_attach(btn, BTN_PRESS_UP, key_press_up_cb);
}

static void key_button_tick_work_handler(struct k_work *work)
{
	ARG_UNUSED(work);
	button_ticks();
	(void)k_work_schedule(&key_button_tick_work, K_MSEC(TICKS_INTERVAL));
}

void key_init(void)
{
	for (int i = 0; i < KEY_COUNT; i++) {
		const struct gpio_dt_spec *spec = &key_gpio_specs[i];
		
		if (!device_is_ready(spec->port)) {
			printk("GPIO port not ready\r\n");
			return;
		}

		(void)gpio_pin_configure_dt(spec, GPIO_INPUT);
	}

	for (int i = 0; i < KEY_COUNT; i++) {
		Button *btn = &key_buttons[i];
		const struct gpio_dt_spec *spec = &key_gpio_specs[i];
		uint8_t active_level = ((spec->dt_flags & GPIO_ACTIVE_LOW) != 0U) ? 0U : 1U;

		printk("button %d active_level: %d\r\n", i, active_level);
		button_init(btn, key_button_level, active_level, (uint8_t)i);
		key_attach_callbacks(btn);
		(void)button_start(btn);
	}

	(void)k_work_schedule(&key_button_tick_work, K_MSEC(TICKS_INTERVAL));
}

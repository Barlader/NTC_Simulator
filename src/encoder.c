#include "encoder.h"
#include "statemachine_zbus.h"

#include <stdbool.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/zbus/zbus.h>

static const struct device *sensor_dev = DEVICE_DT_GET(DT_ALIAS(encoder0));
static struct k_work_delayable encoder_work;
static bool encoder_running = false;
static uint32_t encoder_period_ms = 50;
static struct sensor_value last_angle = {0, 0};
static bool last_angle_valid = false;

/* Periodic encoder read */
static void encoder_read_work_handler(struct k_work *work)
{
	ARG_UNUSED(work);

	if (!sensor_dev || !device_is_ready(sensor_dev)) {
		printk("Encoder device not ready\r\n");
		return;
	}

	struct sensor_value angle;
	int ret = sensor_sample_fetch(sensor_dev);

	if (ret != 0) {
		printk("Encoder sample fetch failed, error: %d\r\n", ret);
		return;
	}

	ret = sensor_channel_get(sensor_dev, SENSOR_CHAN_ROTATION, &angle);
	if (ret != 0) {
		printk("Encoder channel get failed, error: %d\r\n", ret);
		return;
	}

	/* Only send message if angle is not zero and has changed */
	if (angle.val1 != 0 || angle.val2 != 0) {
		bool angle_changed = false;
		if (!last_angle_valid) {
			/* First reading, mark as valid and send */
			angle_changed = true;
			last_angle_valid = true;
		} else if (angle.val1 != last_angle.val1 || angle.val2 != last_angle.val2) {
			/* Angle has changed */
			angle_changed = true;
		}

		if (angle_changed) {
			/* Update last angle */
			last_angle = angle;
			/* Send encoder message to state machine via ZBus */
			struct statemachine_msg msg = {
				.type = STATEMACHINE_MSG_ENCODER,
				.data.encoder = {
					.angle = angle,
				}
			};
			(void)zbus_chan_pub(&statemachine_msg_chan, &msg, K_MSEC(100));
		}
	} else {
		/* Angle is zero, reset last_angle_valid so next non-zero value will be sent */
		last_angle_valid = false;
	}
	
	if (encoder_running) {
		k_work_schedule(&encoder_work, K_MSEC(encoder_period_ms));
	}
}

int encoder_init(void)
{
	if (!device_is_ready(sensor_dev)) {
		printk("Sensor device not ready\r\n");
		return -1;
	}

	k_work_init_delayable(&encoder_work, encoder_read_work_handler);
	
	return 0;
}

int encoder_start(uint32_t period_ms)
{
	if (!device_is_ready(sensor_dev)) {
		printk("Sensor device not ready\r\n");
		return -1;
	}

	if (encoder_running) {
		printk("Encoder already running\r\n");
		return -1;
	}

	encoder_period_ms = period_ms;
	encoder_running = true;
	k_work_schedule(&encoder_work, K_MSEC(period_ms));
	
	return 0;
}

void encoder_stop(void)
{
	encoder_running = false;
	k_work_cancel_delayable(&encoder_work);
}

int encoder_read(struct sensor_value *angle)
{
	if (!sensor_dev || !device_is_ready(sensor_dev)) {
		return -1;
	}

	if (angle == NULL) {
		return -1;
	}

	int ret = sensor_sample_fetch(sensor_dev);
	if (ret != 0) {
		return ret;
	}

	ret = sensor_channel_get(sensor_dev, SENSOR_CHAN_ROTATION, angle);
	if (ret != 0) {
		return ret;
	}

	return 0;
}


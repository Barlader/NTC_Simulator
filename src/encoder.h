#ifndef _ENCODER_H_
#define _ENCODER_H_

#include <stdint.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/sensor.h>

/**
 * @brief Initialize encoder module
 * @return 0 on success, negative error code on failure
 */
int encoder_init(void);

/**
 * @brief Start periodic encoder reading
 * @param period_ms Reading period in milliseconds
 * @return 0 on success, negative error code on failure
 */
int encoder_start(uint32_t period_ms);

/**
 * @brief Stop periodic encoder reading
 */
void encoder_stop(void);

/**
 * @brief Read encoder angle value
 * @param angle Pointer to sensor_value structure to store the angle
 * @return 0 on success, negative error code on failure
 */
int encoder_read(struct sensor_value *angle);

#endif /* _ENCODER_H_ */


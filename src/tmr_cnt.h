#ifndef _TMR_CNT_H_
#define _TMR_CNT_H_

#include <stdint.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/counter.h>

/**
 * @brief Initialize timer counter module
 * @return 0 on success, negative error code on failure
 */
int tmr_cnt_init(void);

/**
 * @brief Get timer counter device
 * @return Pointer to counter device, NULL if not initialized
 */
const struct device *tmr_cnt_get_device(void);

/**
 * @brief Test timer counter functionality
 * @return 0 on success, negative error code on failure
 */
int tmr_cnt_test(void);

/**
 * @brief Start timer counter
 * @return 0 on success, negative error code on failure
 */
int tmr_cnt_start(void);

/**
 * @brief Stop timer counter
 * @return 0 on success, negative error code on failure
 */
int tmr_cnt_stop(void);

/**
 * @brief Get current counter value
 * @param cnt Pointer to store counter value
 * @return 0 on success, negative error code on failure
 */
int tmr_cnt_get_value(uint32_t *cnt);

#endif /* _TMR_CNT_H_ */


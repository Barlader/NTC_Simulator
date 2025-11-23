#ifndef _STORAGE_TEST_H_
#define _STORAGE_TEST_H_

#include <stdint.h>
#include <zephyr/kernel.h>

/**
 * @brief Run full page read/write test for GD25Qxx flash
 * @return 0 on success, negative error code on failure
 */
int storage_function_test(void);

/**
 * @brief Initialize storage and run test loop
 * @return 0 on success, negative error code on failure
 */
int storage_init(void);

#endif /* _STORAGE_TEST_H_ */


#ifndef _MCP4728_TEST_H_
#define _MCP4728_TEST_H_

#include <stdint.h>
#include <zephyr/kernel.h>

/**
 * @brief Run MCP4728 DAC test with triangle wave generation
 * @return 0 on success, negative error code on failure
 */
int mcp4728_test(void);

#endif /* _MCP4728_TEST_H_ */


#include "mcp4728_test.h"

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include "mcp4728.h"

/**
 * @brief Run MCP4728 DAC test with triangle wave generation
 * @return 0 on success, negative error code on failure
 */
int mcp4728_test(void)
{
	uint32_t live_count = 0;
	printk("=== MCP4728 DAC Test ===\r\n");
	printk("Generating triangle wave on all channels...\r\n");
	while (1) {
		for (uint16_t v = 0; v <= MCP4728_DAC_MAX_VALUE; v += 16) {
			uint16_t va = v;
			uint16_t vb = v;
			uint16_t vc = v;
			uint16_t vd = v;
			mcp4728_fast_write_all(va, vb, vc, vd);
			k_sleep(K_MSEC(100));
			k_sleep(K_MSEC(10));
		}
		for (int v = MCP4728_DAC_MAX_VALUE; v >= 0; v -= 16) {
			uint16_t va = (uint16_t)v;
			uint16_t vb = (uint16_t)v;
			uint16_t vc = (uint16_t)v;
			uint16_t vd = (uint16_t)v;
			mcp4728_fast_write_all(va, vb, vc, vd);
			k_sleep(K_MSEC(100));
			k_sleep(K_MSEC(10));
		}
		k_sleep(K_MSEC(1000));
		printk("Live %d\r\n", live_count++);
	}
	return 0;
}


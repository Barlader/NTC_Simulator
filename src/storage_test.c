#include "storage_test.h"

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/drivers/gpio.h>
#include <string.h>
#include "gd25qxx.h"

static struct gd25qxx_device gd25qxx;
static const struct device *spi_dev;

#define CONFIG_STORAGE_TEST_ENABLED 0

#if CONFIG_STORAGE_TEST_ENABLED
/**
 * @brief Run full page read/write test for GD25Qxx flash
 * @return 0 on success, negative error code on failure
 */
int storage_function_test(void)
{
	int ret;
	uint32_t page_addr;
	uint32_t total_pages;
	uint32_t pages_per_sector;
	uint32_t current_sector;
	uint32_t sector_addr;
	uint8_t buffer[256];
	uint8_t status;
	bool test_passed = true;
	size_t i;
	uint32_t page_num;
	uint32_t write_errors = 0;
	uint32_t read_errors = 0;
	uint32_t verify_errors = 0;
	printk("\r\n=== GD25Qxx Full Page Test ===\r\n");
	if (!gd25qxx.initialized) {
		printk("ERROR: GD25Qxx not initialized\r\n");
		return -1;
	}
	total_pages = gd25qxx.capacity / GD25QXX_PAGE_SIZE;
	pages_per_sector = GD25QXX_SECTOR_SIZE / GD25QXX_PAGE_SIZE;
	printk("Flash capacity: %d bytes\r\n", gd25qxx.capacity);
	printk("Total pages: %d\r\n", total_pages);
	printk("Pages per sector: %d\r\n", pages_per_sector);
	printk("\r\n--- Step 1: Erase All Sectors ---\r\n");
	current_sector = 0;
	sector_addr = 0;
	while (sector_addr < gd25qxx.capacity) {
		ret = gd25qxx_sector_erase(&gd25qxx, sector_addr);
		if (ret != 0) {
			printk("ERROR: Sector erase failed at 0x%06X (ret=%d)\r\n", sector_addr, ret);
			test_passed = false;
		} else {
			if ((current_sector % 16) == 0) {
				printk("Erased sector %d (0x%06X)\r\n", current_sector, sector_addr);
			}
		}
		sector_addr += GD25QXX_SECTOR_SIZE;
		current_sector++;
	}
	printk("Total sectors erased: %d\r\n", current_sector);
	k_sleep(K_MSEC(100));
	ret = gd25qxx_read_status(&gd25qxx, &status);
	if (ret == 0) {
		printk("Status register: 0x%02X\r\n", status);
	}
	printk("\r\n--- Step 2: Write All Pages ---\r\n");
	page_addr = 0;
	page_num = 0;
	while (page_addr < gd25qxx.capacity) {
		for (i = 0; i < sizeof(buffer); i++) {
			buffer[i] = (uint8_t)((page_num + i) & 0xFF);
		}
		ret = gd25qxx_write(&gd25qxx, page_addr, buffer, sizeof(buffer));
		if (ret != 0) {
			printk("ERROR: Write failed at page %d (0x%06X, ret=%d)\r\n",
			       page_num, page_addr, ret);
			write_errors++;
			test_passed = false;
		} else {
			if ((page_num % 64) == 0) {
				printk("Written page %d/%d (0x%06X)\r\n", page_num, total_pages, page_addr);
			}
		}
		page_addr += GD25QXX_PAGE_SIZE;
		page_num++;
		k_sleep(K_MSEC(10));
	}
	printk("Total pages written: %d, Errors: %d\r\n", page_num, write_errors);
	k_sleep(K_MSEC(100));
	printk("\r\n--- Step 3: Read and Verify All Pages ---\r\n");
	page_addr = 0;
	page_num = 0;
	while (page_addr < gd25qxx.capacity) {
		memset(buffer, 0, sizeof(buffer));
		ret = gd25qxx_read(&gd25qxx, page_addr, buffer, sizeof(buffer));
		if (ret != 0) {
			printk("ERROR: Read failed at page %d (0x%06X, ret=%d)\r\n",
			       page_num, page_addr, ret);
			read_errors++;
			test_passed = false;
		} else {
			bool page_match = true;
			for (i = 0; i < sizeof(buffer); i++) {
				uint8_t expected = (uint8_t)((page_num + i) & 0xFF);
				if (buffer[i] != expected) {
					if (page_match) {
						printk("ERROR: Page %d (0x%06X) data mismatch at offset %d: "
						       "expected=0x%02X, read=0x%02X\r\n",
						       page_num, page_addr, i, expected, buffer[i]);
					}
					page_match = false;
					verify_errors++;
					test_passed = false;
					break;
				}
			}
		}
		page_addr += GD25QXX_PAGE_SIZE;
		page_num++;
		if ((page_num % 64) == 0) {
			printk("Verified page %d/%d (0x%06X)\r\n", page_num, total_pages, page_addr);
		}
	}
	printk("Total pages verified: %d\r\n", page_num);
	printk("Read errors: %d, Verify errors: %d\r\n", read_errors, verify_errors);
	printk("\r\n--- Step 4: Erase Verification ---\r\n");
	sector_addr = 0;
	current_sector = 0;
	while (sector_addr < gd25qxx.capacity) {
		ret = gd25qxx_sector_erase(&gd25qxx, sector_addr);
		if (ret != 0) {
			printk("ERROR: Erase failed at sector %d (0x%06X, ret=%d)\r\n",
			       current_sector, sector_addr, ret);
			test_passed = false;
		}
		sector_addr += GD25QXX_SECTOR_SIZE;
		current_sector++;
	}
	k_sleep(K_MSEC(100));
	page_addr = 0;
	page_num = 0;
	uint32_t erase_verify_errors = 0;
	while (page_addr < gd25qxx.capacity && erase_verify_errors < 10) {
		memset(buffer, 0xFF, sizeof(buffer));
		ret = gd25qxx_read(&gd25qxx, page_addr, buffer, sizeof(buffer));
		if (ret != 0) {
			printk("ERROR: Read after erase failed at page %d (0x%06X, ret=%d)\r\n",
			       page_num, page_addr, ret);
			erase_verify_errors++;
			test_passed = false;
		} else {
			bool all_ff = true;
			for (i = 0; i < sizeof(buffer); i++) {
				if (buffer[i] != 0xFF) {
					all_ff = false;
					break;
				}
			}
			if (!all_ff) {
				printk("ERROR: Page %d (0x%06X) not fully erased\r\n",
				       page_num, page_addr);
				erase_verify_errors++;
				test_passed = false;
			}
		}
		page_addr += GD25QXX_PAGE_SIZE;
		page_num++;
	}
	if (erase_verify_errors == 0) {
		printk("Erase verification PASSED: Sampled pages are all 0xFF\r\n");
	} else {
		printk("Erase verification FAILED: %d errors found\r\n", erase_verify_errors);
	}
	printk("\r\n=== Test Summary ===\r\n");
	printk("Total pages tested: %d\r\n", total_pages);
	printk("Write errors: %d\r\n", write_errors);
	printk("Read errors: %d\r\n", read_errors);
	printk("Verify errors: %d\r\n", verify_errors);
	printk("Erase verify errors: %d\r\n", erase_verify_errors);
	if (test_passed) {
		printk("ALL TESTS PASSED!\r\n");
	} else {
		printk("SOME TESTS FAILED!\r\n");
	}
	printk("=== GD25Qxx Full Page Test Complete ===\r\n\r\n");
	return test_passed ? 0 : -1;
}
#endif
/**
 * @brief Initialize storage and run test loop
 * @return 0 on success, negative error code on failure
 */
int storage_init(void)
{
	printk("=== SPI Bus Test Program ===\r\n");
	spi_dev = DEVICE_DT_GET(DT_NODELABEL(spi1));
	if (!device_is_ready(spi_dev)) {
		printk("ERROR: SPI1 device not ready\r\n");
		return -1;
	}
	if (gd25qxx_init(&gd25qxx, spi_dev, 8000000) != 0) {
		printk("ERROR: Failed to initialize GD25Qxx\r\n");
		return -1;
	}
	printk("GD25Qxx initialized successfully\r\n");
	printk("\r\n=== Reading JEDEC ID from Flash ===\r\n");

	uint8_t jedec_id[3] = {0};
	int ret = gd25qxx_read_jedec_id(&gd25qxx, jedec_id);
	if (ret == 0) {
		printk("JEDEC ID: 0x%02X 0x%02X 0x%02X\r\n", jedec_id[0], jedec_id[1], jedec_id[2]);
	} else {
		printk("Failed to read JEDEC ID (error: %d)\r\n", ret);
	}

	#if CONFIG_STORAGE_TEST_ENABLED
	if (storage_function_test() != 0) {
		printk("Storage function test failed\r\n");
		return -1;
	}
	#endif
	return 0;
}


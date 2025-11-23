#ifndef _GD25QXX_H_
#define _GD25QXX_H_

#include <stdint.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/drivers/gpio.h>

/* GD25Qxx SPI NOR Flash Commands */
#define GD25QXX_CMD_WRITE_ENABLE		0x06
#define GD25QXX_CMD_WRITE_DISABLE		0x04
#define GD25QXX_CMD_READ_STATUS_REG1		0x05
#define GD25QXX_CMD_READ_STATUS_REG2		0x35
#define GD25QXX_CMD_WRITE_STATUS_REG		0x01
#define GD25QXX_CMD_PAGE_PROGRAM		0x02
#define GD25QXX_CMD_QUAD_PAGE_PROGRAM		0x32
#define GD25QXX_CMD_SECTOR_ERASE		0x20
#define GD25QXX_CMD_BLOCK_ERASE_32K		0x52
#define GD25QXX_CMD_BLOCK_ERASE_64K		0xD8
#define GD25QXX_CMD_CHIP_ERASE			0xC7
#define GD25QXX_CMD_POWER_DOWN			0xB9
#define GD25QXX_CMD_RELEASE_POWER_DOWN		0xAB
#define GD25QXX_CMD_DEVICE_ID			0xAB
#define GD25QXX_CMD_JEDEC_ID			0x9F
#define GD25QXX_CMD_READ_DATA			0x03
#define GD25QXX_CMD_FAST_READ			0x0B
#define GD25QXX_CMD_READ_UNIQUE_ID		0x4B

/* Status Register Bits */
#define GD25QXX_STATUS_BUSY			BIT(0)
#define GD25QXX_STATUS_WEL			BIT(1)
#define GD25QXX_STATUS_BP0			BIT(2)
#define GD25QXX_STATUS_BP1			BIT(3)
#define GD25QXX_STATUS_BP2			BIT(4)
#define GD25QXX_STATUS_TB			BIT(5)
#define GD25QXX_STATUS_SEC			BIT(6)
#define GD25QXX_STATUS_SRP0			BIT(7)

/* Flash Parameters */
#define GD25QXX_PAGE_SIZE			256
#define GD25QXX_SECTOR_SIZE			4096
#define GD25QXX_BLOCK_32K_SIZE			32768
#define GD25QXX_BLOCK_64K_SIZE			65536

/* Timeout values (in milliseconds) */
#define GD25QXX_TIMEOUT_WRITE			100
#define GD25QXX_TIMEOUT_ERASE_SECTOR		1000
#define GD25QXX_TIMEOUT_ERASE_BLOCK		2000
#define GD25QXX_TIMEOUT_ERASE_CHIP		30000

/**
 * @brief GD25Qxx device structure
 */
struct gd25qxx_device {
	const struct device *spi_dev;
	struct spi_config spi_cfg;
	bool initialized;
	uint32_t capacity;	/* Capacity in bytes */
	uint8_t jedec_id[3];	/* JEDEC ID: [Manufacturer, Memory Type, Capacity] */
};

/**
 * @brief Initialize GD25Qxx SPI NOR Flash
 * @param dev Pointer to GD25Qxx device structure
 * @param spi_dev_name SPI device name (e.g., DT_NODELABEL(spi1))
 * @param frequency SPI frequency in Hz
 * @return 0 on success, negative error code on failure
 */
int gd25qxx_init(struct gd25qxx_device *dev, const struct device *spi_dev, uint32_t frequency);

/**
 * @brief Read data from flash
 * @param dev Pointer to GD25Qxx device structure
 * @param addr Start address (24-bit)
 * @param data Pointer to buffer to store read data
 * @param len Number of bytes to read
 * @return 0 on success, negative error code on failure
 */
int gd25qxx_read(struct gd25qxx_device *dev, uint32_t addr, uint8_t *data, size_t len);

/**
 * @brief Write data to flash (page program)
 * @param dev Pointer to GD25Qxx device structure
 * @param addr Start address (24-bit)
 * @param data Pointer to data to write
 * @param len Number of bytes to write (must not exceed page boundary)
 * @return 0 on success, negative error code on failure
 */
int gd25qxx_write(struct gd25qxx_device *dev, uint32_t addr, const uint8_t *data, size_t len);

/**
 * @brief Erase a sector (4KB)
 * @param dev Pointer to GD25Qxx device structure
 * @param addr Sector address (must be aligned to 4KB boundary)
 * @return 0 on success, negative error code on failure
 */
int gd25qxx_sector_erase(struct gd25qxx_device *dev, uint32_t addr);

/**
 * @brief Erase a 32KB block
 * @param dev Pointer to GD25Qxx device structure
 * @param addr Block address (must be aligned to 32KB boundary)
 * @return 0 on success, negative error code on failure
 */
int gd25qxx_block_erase_32k(struct gd25qxx_device *dev, uint32_t addr);

/**
 * @brief Erase a 64KB block
 * @param dev Pointer to GD25Qxx device structure
 * @param addr Block address (must be aligned to 64KB boundary)
 * @return 0 on success, negative error code on failure
 */
int gd25qxx_block_erase_64k(struct gd25qxx_device *dev, uint32_t addr);

/**
 * @brief Erase entire chip
 * @param dev Pointer to GD25Qxx device structure
 * @return 0 on success, negative error code on failure
 */
int gd25qxx_chip_erase(struct gd25qxx_device *dev);

/**
 * @brief Read JEDEC ID
 * @param dev Pointer to GD25Qxx device structure
 * @param jedec_id Pointer to store 3-byte JEDEC ID
 * @return 0 on success, negative error code on failure
 */
int gd25qxx_read_jedec_id(struct gd25qxx_device *dev, uint8_t *jedec_id);

/**
 * @brief Wait for flash to be ready (not busy)
 * @param dev Pointer to GD25Qxx device structure
 * @param timeout_ms Timeout in milliseconds
 * @return 0 on success, negative error code on failure
 */
int gd25qxx_wait_ready(struct gd25qxx_device *dev, uint32_t timeout_ms);

/**
 * @brief Read status register
 * @param dev Pointer to GD25Qxx device structure
 * @param status Pointer to store status register value
 * @return 0 on success, negative error code on failure
 */
int gd25qxx_read_status(struct gd25qxx_device *dev, uint8_t *status);

#endif /* _GD25QXX_H_ */


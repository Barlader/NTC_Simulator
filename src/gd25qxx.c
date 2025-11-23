#include "gd25qxx.h"

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/drivers/gpio.h>
#include <string.h>

/**
 * @brief Send a command to flash (write only, no response)
 * @param dev Pointer to GD25Qxx device structure
 * @param cmd Command byte
 * @return 0 on success, negative error code on failure
 */
static int gd25qxx_send_cmd(struct gd25qxx_device *dev, uint8_t cmd)
{
	const struct spi_buf tx_buf = {
		.buf = &cmd,
		.len = 1,
	};
	const struct spi_buf_set tx_set = {
		.buffers = &tx_buf,
		.count = 1,
	};
	return spi_write(dev->spi_dev, &dev->spi_cfg, &tx_set);
}

/**
 * @brief Read status register
 * @param dev Pointer to GD25Qxx device structure
 * @param status Pointer to store status register value
 * @return 0 on success, negative error code on failure
 */
int gd25qxx_read_status(struct gd25qxx_device *dev, uint8_t *status)
{
	int ret;
	uint8_t tx_buf[2] = {GD25QXX_CMD_READ_STATUS_REG1, 0x00};
	uint8_t rx_buf[2] = {0};
	const struct spi_buf tx_bufs[] = {
		{
			.buf = tx_buf,
			.len = sizeof(tx_buf),
		},
	};
	const struct spi_buf rx_bufs[] = {
		{
			.buf = rx_buf,
			.len = sizeof(rx_buf),
		},
	};
	const struct spi_buf_set tx_set = {
		.buffers = tx_bufs,
		.count = 1,
	};
	const struct spi_buf_set rx_set = {
		.buffers = rx_bufs,
		.count = 1,
	};
	ret = spi_transceive(dev->spi_dev, &dev->spi_cfg, &tx_set, &rx_set);
	if (ret != 0) {
		return ret;
	}
	*status = rx_buf[1];
	return 0;
}

/**
 * @brief Wait for flash to be ready (not busy)
 * @param dev Pointer to GD25Qxx device structure
 * @param timeout_ms Timeout in milliseconds
 * @return 0 on success, negative error code on failure
 */
int gd25qxx_wait_ready(struct gd25qxx_device *dev, uint32_t timeout_ms)
{
	uint8_t status;
	int64_t start_time = k_uptime_get();
	while (k_uptime_get() - start_time < timeout_ms) {
		if (gd25qxx_read_status(dev, &status) != 0) {
			return -EIO;
		}
		if (!(status & GD25QXX_STATUS_BUSY)) {
			return 0;
		}
		k_sleep(K_MSEC(1));
	}
	return -ETIMEDOUT;
}

/**
 * @brief Write enable
 * @param dev Pointer to GD25Qxx device structure
 * @return 0 on success, negative error code on failure
 */
static int gd25qxx_write_enable(struct gd25qxx_device *dev)
{
	int ret;
	ret = gd25qxx_send_cmd(dev, GD25QXX_CMD_WRITE_ENABLE);
	if (ret != 0) {
		return ret;
	}
	k_sleep(K_MSEC(1));
	return 0;
}

/**
 * @brief Read JEDEC ID
 * @param dev Pointer to GD25Qxx device structure
 * @param jedec_id Pointer to store 3-byte JEDEC ID
 * @return 0 on success, negative error code on failure
 */
int gd25qxx_read_jedec_id(struct gd25qxx_device *dev, uint8_t *jedec_id)
{
	int ret;
	uint8_t tx_buf[4] = {GD25QXX_CMD_JEDEC_ID, 0x00, 0x00, 0x00};
	uint8_t rx_buf[4] = {0};
	const struct spi_buf tx_bufs[] = {
		{
			.buf = tx_buf,
			.len = sizeof(tx_buf),
		},
	};
	const struct spi_buf rx_bufs[] = {
		{
			.buf = rx_buf,
			.len = sizeof(rx_buf),
		},
	};
	const struct spi_buf_set tx_set = {
		.buffers = tx_bufs,
		.count = 1,
	};
	const struct spi_buf_set rx_set = {
		.buffers = rx_bufs,
		.count = 1,
	};
	ret = spi_transceive(dev->spi_dev, &dev->spi_cfg, &tx_set, &rx_set);
	if (ret != 0) {
		return ret;
	}
	jedec_id[0] = rx_buf[1];
	jedec_id[1] = rx_buf[2];
	jedec_id[2] = rx_buf[3];
	return 0;
}

/**
 * @brief Initialize GD25Qxx SPI NOR Flash
 * @param dev Pointer to GD25Qxx device structure
 * @param spi_dev SPI device pointer
 * @param frequency SPI frequency in Hz
 * @return 0 on success, negative error code on failure
 */
int gd25qxx_init(struct gd25qxx_device *dev, const struct device *spi_dev, uint32_t frequency)
{
	int ret;
	uint8_t jedec_id[3] = {0};
	if (!device_is_ready(spi_dev)) {
		printk("GD25Qxx: SPI device not ready\r\n");
		return -ENODEV;
	}
	dev->spi_dev = spi_dev;
	dev->initialized = false;
	dev->capacity = 0;
	memset(dev->jedec_id, 0, sizeof(dev->jedec_id));
	static const struct gpio_dt_spec cs_gpio =
		GPIO_DT_SPEC_GET_BY_IDX(DT_NODELABEL(spi1), cs_gpios, 0);
	if (!gpio_is_ready_dt(&cs_gpio)) {
		printk("GD25Qxx: CS GPIO not ready\r\n");
		return -ENODEV;
	}
	dev->spi_cfg.frequency = frequency;
	dev->spi_cfg.operation = SPI_OP_MODE_MASTER | SPI_WORD_SET(8) | SPI_TRANSFER_MSB |
				 SPI_MODE_CPOL | SPI_MODE_CPHA;
	dev->spi_cfg.cs = (struct spi_cs_control){
		.gpio = cs_gpio,
		.delay = 2,
	};
	ret = gd25qxx_read_jedec_id(dev, jedec_id);
	if (ret != 0) {
		printk("GD25Qxx: Failed to read JEDEC ID\r\n");
		return ret;
	}
	memcpy(dev->jedec_id, jedec_id, sizeof(jedec_id));
	printk("GD25Qxx: JEDEC ID: 0x%02X 0x%02X 0x%02X\r\n",
	       jedec_id[0], jedec_id[1], jedec_id[2]);
	if (jedec_id[0] != 0xC8) {
		printk("GD25Qxx: Warning: Manufacturer ID 0x%02X is not GigaDevice (0xC8)\r\n",
		       jedec_id[0]);
	}
	switch (jedec_id[2]) {
	case 0x14:
		dev->capacity = 1024 * 1024;
		printk("GD25Qxx: Capacity: 1MB (GD25Q80)\r\n");
		break;
	case 0x15:
		dev->capacity = 2 * 1024 * 1024;
		printk("GD25Qxx: Capacity: 2MB (GD25Q16)\r\n");
		break;
	case 0x16:
		dev->capacity = 4 * 1024 * 1024;
		printk("GD25Qxx: Capacity: 4MB (GD25Q32)\r\n");
		break;
	case 0x17:
		dev->capacity = 8 * 1024 * 1024;
		printk("GD25Qxx: Capacity: 8MB (GD25Q64)\r\n");
		break;
	case 0x18:
		dev->capacity = 16 * 1024 * 1024;
		printk("GD25Qxx: Capacity: 16MB (GD25Q128)\r\n");
		break;
	default:
		printk("GD25Qxx: Warning: Unknown capacity code 0x%02X\r\n", jedec_id[2]);
		dev->capacity = 1024 * 1024;
		break;
	}
	ret = gd25qxx_wait_ready(dev, 100);
	if (ret != 0) {
		printk("GD25Qxx: Flash not ready after init\r\n");
		return ret;
	}
	dev->initialized = true;
	printk("GD25Qxx: Initialized successfully\r\n");
	return 0;
}

/**
 * @brief Read data from flash
 * @param dev Pointer to GD25Qxx device structure
 * @param addr Start address (24-bit)
 * @param data Pointer to buffer to store read data
 * @param len Number of bytes to read
 * @return 0 on success, negative error code on failure
 */
int gd25qxx_read(struct gd25qxx_device *dev, uint32_t addr, uint8_t *data, size_t len)
{
	int ret;
	uint8_t tx_buf[4];
	const struct spi_buf tx_bufs[] = {
		{
			.buf = tx_buf,
			.len = 4,
		},
	};
	const struct spi_buf_set tx_set = {
		.buffers = tx_bufs,
		.count = 1,
	};
	if (!dev->initialized) {
		return -ENODEV;
	}
	if (data == NULL || len == 0) {
		return -EINVAL;
	}
	if (addr + len > dev->capacity) {
		return -EINVAL;
	}
	tx_buf[0] = GD25QXX_CMD_READ_DATA;
	tx_buf[1] = (addr >> 16) & 0xFF;
	tx_buf[2] = (addr >> 8) & 0xFF;
	tx_buf[3] = addr & 0xFF;
	while (len > 0) {
		size_t chunk_len = (len > 256) ? 256 : len;
		uint8_t rx_chunk[260];
		const struct spi_buf rx_bufs[] = {
			{
				.buf = rx_chunk,
				.len = 4 + chunk_len,
			},
		};
		const struct spi_buf_set rx_set = {
			.buffers = rx_bufs,
			.count = 1,
		};
		memcpy(rx_chunk, tx_buf, 4);
		memset(rx_chunk + 4, 0, chunk_len);
		ret = spi_transceive(dev->spi_dev, &dev->spi_cfg, &tx_set, &rx_set);
		if (ret != 0) {
			return ret;
		}
		memcpy(data, rx_chunk + 4, chunk_len);
		data += chunk_len;
		len -= chunk_len;
		if (len > 0) {
			addr += chunk_len;
			tx_buf[1] = (addr >> 16) & 0xFF;
			tx_buf[2] = (addr >> 8) & 0xFF;
			tx_buf[3] = addr & 0xFF;
		}
	}
	return 0;
}

/**
 * @brief Write data to flash (page program)
 * @param dev Pointer to GD25Qxx device structure
 * @param addr Start address (24-bit)
 * @param data Pointer to data to write
 * @param len Number of bytes to write (must not exceed page boundary)
 * @return 0 on success, negative error code on failure
 */
int gd25qxx_write(struct gd25qxx_device *dev, uint32_t addr, const uint8_t *data, size_t len)
{
	int ret;
	uint8_t tx_buf[260];
	if (!dev->initialized) {
		return -ENODEV;
	}
	if (data == NULL || len == 0) {
		return -EINVAL;
	}
	if (addr + len > dev->capacity) {
		return -EINVAL;
	}
	if (len > GD25QXX_PAGE_SIZE) {
		return -EINVAL;
	}
	if ((addr % GD25QXX_PAGE_SIZE) + len > GD25QXX_PAGE_SIZE) {
		return -EINVAL;
	}
	ret = gd25qxx_wait_ready(dev, GD25QXX_TIMEOUT_WRITE);
	if (ret != 0) {
		return ret;
	}
	ret = gd25qxx_write_enable(dev);
	if (ret != 0) {
		return ret;
	}
	tx_buf[0] = GD25QXX_CMD_PAGE_PROGRAM;
	tx_buf[1] = (addr >> 16) & 0xFF;
	tx_buf[2] = (addr >> 8) & 0xFF;
	tx_buf[3] = addr & 0xFF;
	memcpy(tx_buf + 4, data, len);
	const struct spi_buf tx_bufs[] = {
		{
			.buf = tx_buf,
			.len = 4 + len,
		},
	};
	const struct spi_buf_set tx_set = {
		.buffers = tx_bufs,
		.count = 1,
	};
	ret = spi_write(dev->spi_dev, &dev->spi_cfg, &tx_set);
	if (ret != 0) {
		return ret;
	}
	ret = gd25qxx_wait_ready(dev, GD25QXX_TIMEOUT_WRITE);
	return ret;
}

/**
 * @brief Erase a sector (4KB)
 * @param dev Pointer to GD25Qxx device structure
 * @param addr Sector address (must be aligned to 4KB boundary)
 * @return 0 on success, negative error code on failure
 */
int gd25qxx_sector_erase(struct gd25qxx_device *dev, uint32_t addr)
{
	int ret;
	uint8_t tx_buf[4];
	if (!dev->initialized) {
		return -ENODEV;
	}
	if (addr >= dev->capacity) {
		return -EINVAL;
	}
	if (addr % GD25QXX_SECTOR_SIZE != 0) {
		return -EINVAL;
	}
	ret = gd25qxx_wait_ready(dev, GD25QXX_TIMEOUT_WRITE);
	if (ret != 0) {
		return ret;
	}
	ret = gd25qxx_write_enable(dev);
	if (ret != 0) {
		return ret;
	}
	tx_buf[0] = GD25QXX_CMD_SECTOR_ERASE;
	tx_buf[1] = (addr >> 16) & 0xFF;
	tx_buf[2] = (addr >> 8) & 0xFF;
	tx_buf[3] = addr & 0xFF;
	const struct spi_buf tx_bufs[] = {
		{
			.buf = tx_buf,
			.len = sizeof(tx_buf),
		},
	};
	const struct spi_buf_set tx_set = {
		.buffers = tx_bufs,
		.count = 1,
	};
	ret = spi_write(dev->spi_dev, &dev->spi_cfg, &tx_set);
	if (ret != 0) {
		return ret;
	}
	ret = gd25qxx_wait_ready(dev, GD25QXX_TIMEOUT_ERASE_SECTOR);
	return ret;
}

/**
 * @brief Erase a 32KB block
 * @param dev Pointer to GD25Qxx device structure
 * @param addr Block address (must be aligned to 32KB boundary)
 * @return 0 on success, negative error code on failure
 */
int gd25qxx_block_erase_32k(struct gd25qxx_device *dev, uint32_t addr)
{
	int ret;
	uint8_t tx_buf[4];
	if (!dev->initialized) {
		return -ENODEV;
	}
	if (addr >= dev->capacity) {
		return -EINVAL;
	}
	if (addr % GD25QXX_BLOCK_32K_SIZE != 0) {
		return -EINVAL;
	}
	ret = gd25qxx_wait_ready(dev, GD25QXX_TIMEOUT_WRITE);
	if (ret != 0) {
		return ret;
	}
	ret = gd25qxx_write_enable(dev);
	if (ret != 0) {
		return ret;
	}
	tx_buf[0] = GD25QXX_CMD_BLOCK_ERASE_32K;
	tx_buf[1] = (addr >> 16) & 0xFF;
	tx_buf[2] = (addr >> 8) & 0xFF;
	tx_buf[3] = addr & 0xFF;
	const struct spi_buf tx_bufs[] = {
		{
			.buf = tx_buf,
			.len = sizeof(tx_buf),
		},
	};
	const struct spi_buf_set tx_set = {
		.buffers = tx_bufs,
		.count = 1,
	};
	ret = spi_write(dev->spi_dev, &dev->spi_cfg, &tx_set);
	if (ret != 0) {
		return ret;
	}
	ret = gd25qxx_wait_ready(dev, GD25QXX_TIMEOUT_ERASE_BLOCK);
	return ret;
}

/**
 * @brief Erase a 64KB block
 * @param dev Pointer to GD25Qxx device structure
 * @param addr Block address (must be aligned to 64KB boundary)
 * @return 0 on success, negative error code on failure
 */
int gd25qxx_block_erase_64k(struct gd25qxx_device *dev, uint32_t addr)
{
	int ret;
	uint8_t tx_buf[4];
	if (!dev->initialized) {
		return -ENODEV;
	}
	if (addr >= dev->capacity) {
		return -EINVAL;
	}
	if (addr % GD25QXX_BLOCK_64K_SIZE != 0) {
		return -EINVAL;
	}
	ret = gd25qxx_wait_ready(dev, GD25QXX_TIMEOUT_WRITE);
	if (ret != 0) {
		return ret;
	}
	ret = gd25qxx_write_enable(dev);
	if (ret != 0) {
		return ret;
	}
	tx_buf[0] = GD25QXX_CMD_BLOCK_ERASE_64K;
	tx_buf[1] = (addr >> 16) & 0xFF;
	tx_buf[2] = (addr >> 8) & 0xFF;
	tx_buf[3] = addr & 0xFF;
	const struct spi_buf tx_bufs[] = {
		{
			.buf = tx_buf,
			.len = sizeof(tx_buf),
		},
	};
	const struct spi_buf_set tx_set = {
		.buffers = tx_bufs,
		.count = 1,
	};
	ret = spi_write(dev->spi_dev, &dev->spi_cfg, &tx_set);
	if (ret != 0) {
		return ret;
	}
	ret = gd25qxx_wait_ready(dev, GD25QXX_TIMEOUT_ERASE_BLOCK);
	return ret;
}

/**
 * @brief Erase entire chip
 * @param dev Pointer to GD25Qxx device structure
 * @return 0 on success, negative error code on failure
 */
int gd25qxx_chip_erase(struct gd25qxx_device *dev)
{
	int ret;
	if (!dev->initialized) {
		return -ENODEV;
	}
	ret = gd25qxx_wait_ready(dev, GD25QXX_TIMEOUT_WRITE);
	if (ret != 0) {
		return ret;
	}
	ret = gd25qxx_write_enable(dev);
	if (ret != 0) {
		return ret;
	}
	ret = gd25qxx_send_cmd(dev, GD25QXX_CMD_CHIP_ERASE);
	if (ret != 0) {
		return ret;
	}
	ret = gd25qxx_wait_ready(dev, GD25QXX_TIMEOUT_ERASE_CHIP);
	return ret;
}


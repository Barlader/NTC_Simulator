#include "st7735s.h"
#include <zephyr/sys/printk.h>

/* ST7735S Command Definitions */
#define ST7735S_NOP         0x00
#define ST7735S_SWRESET     0x01
#define ST7735S_RDDID       0x04
#define ST7735S_RDDST       0x09
#define ST7735S_SLPIN       0x10
#define ST7735S_SLPOUT      0x11
#define ST7735S_PTLON       0x12
#define ST7735S_NORON       0x13
#define ST7735S_INVOFF      0x20
#define ST7735S_INVON       0x21
#define ST7735S_DISPOFF     0x28
#define ST7735S_DISPON      0x29
#define ST7735S_CASET       0x2A
#define ST7735S_RASET       0x2B
#define ST7735S_RAMWR       0x2C
#define ST7735S_RAMRD       0x2E
#define ST7735S_PTLAR       0x30
#define ST7735S_COLMOD      0x3A
#define ST7735S_MADCTL      0x36
#define ST7735S_FRMCTR1     0xB1
#define ST7735S_FRMCTR2     0xB2
#define ST7735S_FRMCTR3     0xB3
#define ST7735S_INVCTR      0xB4
#define ST7735S_DISSET5     0xB6
#define ST7735S_PWCTR1      0xC0
#define ST7735S_PWCTR2      0xC1
#define ST7735S_PWCTR3      0xC2
#define ST7735S_PWCTR4      0xC3
#define ST7735S_PWCTR5      0xC4
#define ST7735S_VMCTR1      0xC5
#define ST7735S_RDID1       0xDA
#define ST7735S_RDID2       0xDB
#define ST7735S_RDID3       0xDC
#define ST7735S_RDID4       0xDD
#define ST7735S_PWCTR6      0xFC
#define ST7735S_GMCTRP1     0xE0
#define ST7735S_GMCTRN1     0xE1

/* Static variables for LCD driver */
static const struct device *lcd_spi_dev = NULL;
static struct spi_config lcd_spi_cfg;
static const struct gpio_dt_spec lcd_cs_gpio = GPIO_DT_SPEC_GET_BY_IDX(DT_NODELABEL(spi2), cs_gpios, 0);
static const struct gpio_dt_spec lcd_reset_gpio = GPIO_DT_SPEC_GET(DT_ALIAS(lcd_reset), gpios);
static const struct gpio_dt_spec lcd_rs_gpio = GPIO_DT_SPEC_GET(DT_ALIAS(lcd_rs), gpios);
static const struct gpio_dt_spec lcd_backlight_gpio = GPIO_DT_SPEC_GET(DT_ALIAS(lcd_back_light), gpios);

/**
 * @brief Send command to ST7735S
 * @param cmd Command byte to send
 */
static void lcd_write_cmd(uint8_t cmd)
{
	gpio_pin_set_dt(&lcd_rs_gpio, 0);
	const struct spi_buf tx_buf = {
		.buf = &cmd,
		.len = 1,
	};
	const struct spi_buf_set tx_set = {
		.buffers = &tx_buf,
		.count = 1,
	};
	spi_write(lcd_spi_dev, &lcd_spi_cfg, &tx_set);
}

/**
 * @brief Send data to ST7735S
 * @param data Data byte to send
 */
static void lcd_write_data(uint8_t data)
{
	gpio_pin_set_dt(&lcd_rs_gpio, 1);
	const struct spi_buf tx_buf = {
		.buf = &data,
		.len = 1,
	};
	const struct spi_buf_set tx_set = {
		.buffers = &tx_buf,
		.count = 1,
	};
	spi_write(lcd_spi_dev, &lcd_spi_cfg, &tx_set);
}

/**
 * @brief Send multiple data bytes to ST7735S
 * @param data Pointer to data buffer
 * @param len Number of bytes to send
 */
static void lcd_write_data_buf(const uint8_t *data, size_t len)
{
	gpio_pin_set_dt(&lcd_rs_gpio, 1);
	const struct spi_buf tx_buf = {
		.buf = (void *)data,
		.len = len,
	};
	const struct spi_buf_set tx_set = {
		.buffers = &tx_buf,
		.count = 1,
	};
	spi_write(lcd_spi_dev, &lcd_spi_cfg, &tx_set);
}

/**
 * @brief Set display address window
 * @param x1 Start column
 * @param y1 Start row
 * @param x2 End column (must be >= x1)
 * @param y2 End row (must be >= y1)
 */
static void lcd_set_address_window(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2)
{
	lcd_write_cmd(ST7735S_CASET);
	if ((USE_HORIZONTAL == 0) || (USE_HORIZONTAL == 1)) {
		lcd_write_data((x1 + 26) >> 8);
		lcd_write_data((x1 + 26) & 0xFF);
		lcd_write_data((x2 + 26) >> 8);
		lcd_write_data((x2 + 26) & 0xFF);
	} else {
		lcd_write_data((x1 + 1) >> 8);
		lcd_write_data((x1 + 1) & 0xFF);
		lcd_write_data((x2 + 1) >> 8);
		lcd_write_data((x2 + 1) & 0xFF);
	}
	lcd_write_cmd(ST7735S_RASET);
	if ((USE_HORIZONTAL == 0) || (USE_HORIZONTAL == 1)) {
		lcd_write_data((y1 + 1) >> 8);
		lcd_write_data((y1 + 1) & 0xFF);
		lcd_write_data((y2 + 1) >> 8);
		lcd_write_data((y2 + 1) & 0xFF);
	} else {
		lcd_write_data((y1 + 26) >> 8);
		lcd_write_data((y1 + 26) & 0xFF);
		lcd_write_data((y2 + 26) >> 8);
		lcd_write_data((y2 + 26) & 0xFF);
	}
	lcd_write_cmd(ST7735S_RAMWR);
}

/**
 * @brief Initialize ST7735S LCD display
 * @return 0 on success, negative error code on failure
 */
int lcd_init(void)
{
	lcd_spi_dev = DEVICE_DT_GET(DT_NODELABEL(spi2));
	if (!device_is_ready(lcd_spi_dev)) {
		printk("ERROR: SPI2 device not ready\r\n");
		return -1;
	}
	if (!gpio_is_ready_dt(&lcd_cs_gpio)) {
		printk("ERROR: CS GPIO not ready\r\n");
		return -1;
	}
	if (!gpio_is_ready_dt(&lcd_reset_gpio)) {
		printk("ERROR: Reset GPIO not ready\r\n");
		return -1;
	}
	if (!gpio_is_ready_dt(&lcd_rs_gpio)) {
		printk("ERROR: RS GPIO not ready\r\n");
		return -1;
	}
	if (!gpio_is_ready_dt(&lcd_backlight_gpio)) {
		printk("ERROR: Backlight GPIO not ready\r\n");
		return -1;
	}
	gpio_pin_configure_dt(&lcd_reset_gpio, GPIO_OUTPUT);
	gpio_pin_configure_dt(&lcd_rs_gpio, GPIO_OUTPUT);
	gpio_pin_configure_dt(&lcd_backlight_gpio, GPIO_OUTPUT);
	gpio_pin_set_dt(&lcd_backlight_gpio, 0);
	gpio_pin_set_dt(&lcd_rs_gpio, 0);
	lcd_spi_cfg.frequency = 40000000;
	lcd_spi_cfg.operation = SPI_OP_MODE_MASTER | SPI_WORD_SET(8) | SPI_TRANSFER_MSB;
	lcd_spi_cfg.cs = (struct spi_cs_control){
		.gpio = lcd_cs_gpio,
		.delay = 10,
	};
	gpio_pin_set_dt(&lcd_reset_gpio, 0);
	k_sleep(K_MSEC(100));
	gpio_pin_set_dt(&lcd_reset_gpio, 1);
	k_sleep(K_MSEC(100));
	lcd_write_cmd(ST7735S_SLPOUT);
	k_sleep(K_MSEC(120));
	lcd_write_cmd(ST7735S_FRMCTR1);
	lcd_write_data(0x05);
	lcd_write_data(0x3C);
	lcd_write_data(0x3C);
	lcd_write_cmd(ST7735S_FRMCTR2);
	lcd_write_data(0x05);
	lcd_write_data(0x3C);
	lcd_write_data(0x3C);
	lcd_write_cmd(ST7735S_FRMCTR3);
	lcd_write_data(0x05);
	lcd_write_data(0x3C);
	lcd_write_data(0x3C);
	lcd_write_data(0x05);
	lcd_write_data(0x3C);
	lcd_write_data(0x3C);
	lcd_write_cmd(ST7735S_INVCTR);
	lcd_write_data(0x03);
	lcd_write_cmd(ST7735S_PWCTR1);
	lcd_write_data(0xAB);
	lcd_write_data(0x0B);
	lcd_write_data(0x04);
	lcd_write_cmd(ST7735S_PWCTR2);
	lcd_write_data(0xC5);
	lcd_write_cmd(ST7735S_PWCTR3);
	lcd_write_data(0x0D);
	lcd_write_data(0x00);
	lcd_write_cmd(ST7735S_PWCTR4);
	lcd_write_data(0x8D);
	lcd_write_data(0x6A);
	lcd_write_cmd(ST7735S_PWCTR5);
	lcd_write_data(0x8D);
	lcd_write_data(0xEE);
	lcd_write_cmd(ST7735S_VMCTR1);
	lcd_write_data(0x0F);
	lcd_write_cmd(ST7735S_GMCTRP1);
	lcd_write_data(0x07);
	lcd_write_data(0x0E);
	lcd_write_data(0x08);
	lcd_write_data(0x07);
	lcd_write_data(0x10);
	lcd_write_data(0x07);
	lcd_write_data(0x02);
	lcd_write_data(0x07);
	lcd_write_data(0x09);
	lcd_write_data(0x0F);
	lcd_write_data(0x25);
	lcd_write_data(0x36);
	lcd_write_data(0x00);
	lcd_write_data(0x08);
	lcd_write_data(0x04);
	lcd_write_data(0x10);
	lcd_write_cmd(ST7735S_GMCTRN1);
	lcd_write_data(0x0A);
	lcd_write_data(0x0D);
	lcd_write_data(0x08);
	lcd_write_data(0x07);
	lcd_write_data(0x0F);
	lcd_write_data(0x07);
	lcd_write_data(0x02);
	lcd_write_data(0x07);
	lcd_write_data(0x09);
	lcd_write_data(0x0F);
	lcd_write_data(0x25);
	lcd_write_data(0x35);
	lcd_write_data(0x00);
	lcd_write_data(0x09);
	lcd_write_data(0x04);
	lcd_write_data(0x10);
	lcd_write_cmd(ST7735S_PWCTR6);
	lcd_write_data(0x80);
	lcd_write_cmd(ST7735S_COLMOD);
	lcd_write_data(0x05);
	lcd_write_cmd(ST7735S_MADCTL);
	if (USE_HORIZONTAL == 0) {
		lcd_write_data(0x08);
	} else if (USE_HORIZONTAL == 1) {
		lcd_write_data(0xC8);
	} else if (USE_HORIZONTAL == 2) {
		lcd_write_data(0x78);
	} else {
		lcd_write_data(0xA8);
	}
	lcd_write_cmd(ST7735S_INVON);
	lcd_write_cmd(ST7735S_DISPON);
	lcd_write_cmd(ST7735S_CASET);
	if ((USE_HORIZONTAL == 0) || (USE_HORIZONTAL == 1)) {
		lcd_write_data(0x00);
		lcd_write_data(0x1A);
		lcd_write_data(0x00);
		lcd_write_data(0x69);
	} else {
		lcd_write_data(0x00);
		lcd_write_data(0x01);
		lcd_write_data(0x00);
		lcd_write_data(0xA0);
	}
	lcd_write_cmd(ST7735S_RASET);
	if ((USE_HORIZONTAL == 0) || (USE_HORIZONTAL == 1)) {
		lcd_write_data(0x00);
		lcd_write_data(0x01);
		lcd_write_data(0x00);
		lcd_write_data(0xA0);
	} else {
		lcd_write_data(0x00);
		lcd_write_data(0x1A);
		lcd_write_data(0x00);
		lcd_write_data(0x69);
	}
	lcd_write_cmd(ST7735S_RAMWR);
	printk("ST7735S LCD initialized (Mode: %d, Resolution: %dx%d)\r\n",
	       USE_HORIZONTAL, ST7735S_WIDTH, ST7735S_HEIGHT);
	return 0;
}

/**
 * @brief Fill rectangle with specified color
 * @param x1 Start column (0 to ST7735S_WIDTH-1)
 * @param y1 Start row (0 to ST7735S_HEIGHT-1)
 * @param x2 End column (0 to ST7735S_WIDTH-1, must be >= x1)
 * @param y2 End row (0 to ST7735S_HEIGHT-1, must be >= y1)
 * @param color RGB565 color value (16-bit)
 */
void lcd_fill_rectangle(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint16_t color)
{
	uint16_t width = x2 - x1 + 1;
	uint16_t height = y2 - y1 + 1;
	uint8_t pixel_data[ST7735S_WIDTH * 2];
	uint8_t color_high = (color >> 8) & 0xFF;
	uint8_t color_low = color & 0xFF;

	for (int i = 0; i < width; i++) {
		pixel_data[i * 2] = color_high;
		pixel_data[i * 2 + 1] = color_low;
	}
	
	lcd_set_address_window(x1, y1, x2, y2);
	for (int row = 0; row < height; row++) {
		lcd_write_data_buf(pixel_data, width * 2);
	}
}

/**
 * @brief Clear LCD screen with specified color
 * @param color RGB565 color value (16-bit, format: RRRRR GGGGGG BBBBB)
 *              Example: 0xF800 = Red, 0x07E0 = Green, 0x001F = Blue
 *              Note: ST7735S expects high byte first, then low byte
 */
void lcd_clear(uint16_t color)
{
	lcd_fill_rectangle(0, 0, ST7735S_WIDTH - 1, ST7735S_HEIGHT - 1, color);
}


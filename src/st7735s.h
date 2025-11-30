#ifndef _ST7735S_H_
#define _ST7735S_H_

#include <stdint.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/devicetree.h>

/* Display orientation configuration */
/* 0 or 1: Portrait mode (80x160) */
/* 2 or 3: Landscape mode (160x80) */
#define USE_HORIZONTAL 2

#if (USE_HORIZONTAL == 0) || (USE_HORIZONTAL == 1)
#define ST7735S_WIDTH  80
#define ST7735S_HEIGHT 160
#else
#define ST7735S_WIDTH  160
#define ST7735S_HEIGHT 80
#endif

/* RGB888 to RGB565 conversion macro */
/* RGB888: 24-bit color (8 bits per channel: R, G, B) */
/* RGB565: 16-bit color (5 bits R, 6 bits G, 5 bits B) */
#define RGB888_TO_RGB565(r, g, b) \
	((((uint16_t)(r) & 0xF8) << 8) | \
	 (((uint16_t)(g) & 0xFC) << 3) | \
	 (((uint16_t)(b) & 0xF8) >> 3))

/**
 * @brief Initialize ST7735S LCD display
 * @return 0 on success, negative error code on failure
 */
int lcd_init(void);

/**
 * @brief Clear LCD screen with specified color
 * @param color RGB565 color value (16-bit, format: RRRRR GGGGGG BBBBB)
 *              Example: 0xF800 = Red, 0x07E0 = Green, 0x001F = Blue
 *              Note: ST7735S expects high byte first, then low byte
 */
void lcd_clear(uint16_t color);

/**
 * @brief Fill rectangle with specified color
 * @param x1 Start column (0 to ST7735S_WIDTH-1)
 * @param y1 Start row (0 to ST7735S_HEIGHT-1)
 * @param x2 End column (0 to ST7735S_WIDTH-1, must be >= x1)
 * @param y2 End row (0 to ST7735S_HEIGHT-1, must be >= y1)
 * @param color RGB565 color value (16-bit)
 */
void lcd_fill_rectangle(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint16_t color);

#endif /* _ST7735S_H_ */


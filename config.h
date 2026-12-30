#ifndef _BOARD_CONFIG_H_
#define _BOARD_CONFIG_H_

#include <driver/gpio.h>

// Audio duplex: mic dan ampli berbagi BCLK + WS
#define AUDIO_INPUT_SAMPLE_RATE  24000
#define AUDIO_OUTPUT_SAMPLE_RATE 24000
#define AUDIO_I2S_GPIO_BCLK GPIO_NUM_4   // D3
#define AUDIO_I2S_GPIO_WS   GPIO_NUM_5   // D4
#define AUDIO_I2S_GPIO_DIN  GPIO_NUM_6   // D5, SD mic
#define AUDIO_I2S_GPIO_DOUT GPIO_NUM_8   // D9, DIN ampli

// Tombol
#define BOOT_BUTTON_GPIO    GPIO_NUM_0   // tombol BOOT di XIAO
#define USER_BUTTON_GPIO    GPIO_NUM_1   // D0, opsional

// LCD GC9A01
#define DISPLAY_SPI_SCK_PIN   GPIO_NUM_7    // D8
#define DISPLAY_SPI_MOSI_PIN  GPIO_NUM_9    // D10
#define DISPLAY_DC_PIN        GPIO_NUM_2    // D1
#define DISPLAY_SPI_CS_PIN    GPIO_NUM_44   // D7
#define DISPLAY_RST_PIN       GPIO_NUM_43   // D6
#define DISPLAY_BACKLIGHT_PIN GPIO_NUM_3    // D2
#define DISPLAY_BACKLIGHT_OUTPUT_INVERT false

#define DISPLAY_WIDTH    240
#define DISPLAY_HEIGHT   240
#define DISPLAY_MIRROR_X true
#define DISPLAY_MIRROR_Y false
#define DISPLAY_SWAP_XY  false
#define DISPLAY_OFFSET_X 0
#define DISPLAY_OFFSET_Y 0

// Lokasi cuaca (default Jakarta), ganti sesuai tempat lu
#define WEATHER_LAT "-6.20"
#define WEATHER_LON "106.82"

#endif

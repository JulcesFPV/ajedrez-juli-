// =====================================================================
//  config.h de la cabeza de Juli
//  Es una copia de la placa Waveshare ESP32-S3-Touch-AMOLED-1.75 de
//  Xiaozhi (mismos pines) + la sección "ROBOT JULI" del final.
//  No tocar los pines de pantalla/audio: son los de Waveshare.
// =====================================================================
#ifndef _BOARD_CONFIG_H_
#define _BOARD_CONFIG_H_

#include <driver/gpio.h>
#include <driver/uart.h>

#define AUDIO_INPUT_SAMPLE_RATE 24000
#define AUDIO_OUTPUT_SAMPLE_RATE 24000

#define AUDIO_INPUT_REFERENCE    true
#if CONFIG_BOARD_TYPE_JULI_HEAD_1_75
#define AUDIO_I2S_GPIO_MCLK GPIO_NUM_42
#define AUDIO_I2S_GPIO_WS GPIO_NUM_45
#define AUDIO_I2S_GPIO_BCLK GPIO_NUM_9
#define AUDIO_I2S_GPIO_DIN GPIO_NUM_10
#define AUDIO_I2S_GPIO_DOUT GPIO_NUM_8
#define EXAMPLE_PIN_NUM_LCD_RST GPIO_NUM_39
#define PIN_NUM_TOUCH_RST GPIO_NUM_40
#define PIN_NUM_TOUCH_INT GPIO_NUM_11
#elif CONFIG_BOARD_TYPE_JULI_HEAD_1_75C
#define AUDIO_I2S_GPIO_MCLK GPIO_NUM_16
#define AUDIO_I2S_GPIO_WS GPIO_NUM_45
#define AUDIO_I2S_GPIO_BCLK GPIO_NUM_9
#define AUDIO_I2S_GPIO_DIN GPIO_NUM_10
#define AUDIO_I2S_GPIO_DOUT GPIO_NUM_8
#define EXAMPLE_PIN_NUM_LCD_RST GPIO_NUM_1
#define PIN_NUM_TOUCH_RST GPIO_NUM_2
#define PIN_NUM_TOUCH_INT GPIO_NUM_11
#endif

#define AUDIO_CODEC_PA_PIN GPIO_NUM_46
#define AUDIO_CODEC_I2C_SDA_PIN GPIO_NUM_15
#define AUDIO_CODEC_I2C_SCL_PIN GPIO_NUM_14
#define AUDIO_CODEC_ES8311_ADDR ES8311_CODEC_DEFAULT_ADDR
#define AUDIO_CODEC_ES7210_ADDR  ES7210_CODEC_DEFAULT_ADDR

#define I2C_ADDRESS         ESP_IO_EXPANDER_I2C_TCA9554_ADDRESS_000
#define BOOT_BUTTON_GPIO GPIO_NUM_0

#define EXAMPLE_PIN_NUM_LCD_CS GPIO_NUM_12
#define EXAMPLE_PIN_NUM_LCD_PCLK GPIO_NUM_38
#define EXAMPLE_PIN_NUM_LCD_DATA0 GPIO_NUM_4
#define EXAMPLE_PIN_NUM_LCD_DATA1 GPIO_NUM_5
#define EXAMPLE_PIN_NUM_LCD_DATA2 GPIO_NUM_6
#define EXAMPLE_PIN_NUM_LCD_DATA3 GPIO_NUM_7

#define DISPLAY_WIDTH 466
#define DISPLAY_HEIGHT 466
#define DISPLAY_MIRROR_X false
#define DISPLAY_MIRROR_Y false
#define DISPLAY_SWAP_XY false

#define DISPLAY_OFFSET_X  0
#define DISPLAY_OFFSET_Y  0

#define DISPLAY_BACKLIGHT_PIN GPIO_NUM_NC
#define DISPLAY_BACKLIGHT_OUTPUT_INVERT false

// =====================================================================
//  ROBOT JULI: enlace con el cuerpo (XIAO ESP32S3)
//  Doc maestro A4 y PROTOCOLO.md del cuerpo. Conector trasero de 8 pines:
//    Waveshare GPIO17 (TX de la cabeza)  -> XIAO D7 (RX)
//    Waveshare GPIO18 (RX de la cabeza)  <- XIAO D6 (TX)
//    GND común.  115200 baudios, 8N1, 3.3 V.
//  OJO 1.75C: en la 1.75C el GPIO16 lo usa el audio; 17 y 18 siguen libres.
// =====================================================================
#define JULI_UART_NUM        UART_NUM_1
#define JULI_UART_TX_PIN     GPIO_NUM_17
#define JULI_UART_RX_PIN     GPIO_NUM_18
#define JULI_UART_BAUD       115200

#define JULI_LATIDO_MS       500    // cada cuánto la cabeza manda {"hb":N}
#define JULI_CUERPO_TIMEOUT_MS 2000 // sin latido del cuerpo -> "cuerpo perdido"
#define JULI_LINEA_MAX       120    // mismo límite que el cuerpo

// 0 = las reacciones a los sensores son locales (cara + frase en pantalla),
//     inmediatas y sin internet (doc A12). Recomendado.
// 1 = además, si la cabeza está en reposo, le cuenta el evento a la IA
//     para que responda con voz. EXPERIMENTAL: depende del servidor.
#define JULI_EVENTOS_A_LA_IA 0

#endif // _BOARD_CONFIG_H_

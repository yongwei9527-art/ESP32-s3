#ifndef _BOARD_CONFIG_H_
#define _BOARD_CONFIG_H_

#include <driver/gpio.h>

#define AUDIO_INPUT_SAMPLE_RATE  16000
#define AUDIO_OUTPUT_SAMPLE_RATE 24000

// XIAO ESP32S3 Sense onboard PDM mic
#define AUDIO_I2S_MIC_GPIO_SCK  GPIO_NUM_42
#define AUDIO_I2S_MIC_GPIO_DIN  GPIO_NUM_41

// MAX98357A I2S amplifier on physical D8/D9/D10
// DIN -> D8(GPIO7), BCLK -> D9(GPIO8), LRC/WS -> D10(GPIO9)
#define AUDIO_I2S_SPK_GPIO_DOUT GPIO_NUM_7
#define AUDIO_I2S_SPK_GPIO_BCLK GPIO_NUM_8
#define AUDIO_I2S_SPK_GPIO_LRCK GPIO_NUM_9

#define BUILTIN_LED_GPIO        GPIO_NUM_21
#define BOOT_BUTTON_GPIO        GPIO_NUM_0
#define PTT_BUTTON_GPIO         GPIO_NUM_NC
#define VOLUME_UP_BUTTON_GPIO   GPIO_NUM_NC
#define VOLUME_DOWN_BUTTON_GPIO GPIO_NUM_NC

#define DISPLAY_SDA_PIN GPIO_NUM_5
#define DISPLAY_SCL_PIN GPIO_NUM_6
#define DISPLAY_WIDTH   128

#if CONFIG_OLED_SSD1306_128X32
#define DISPLAY_HEIGHT 32
#elif CONFIG_OLED_SSD1306_128X64
#define DISPLAY_HEIGHT 64
#elif CONFIG_OLED_SH1106_128X64
#define DISPLAY_HEIGHT 64
#define SH1106
#else
#error "OLED display type is not selected"
#endif

#define DISPLAY_MIRROR_X true
#define DISPLAY_MIRROR_Y true
#define DISPLAY_I2C_ADDR 0x3C
// Enable onboard OLED for XIAO expansion board.
#define XIAO_USE_OLED_DISPLAY 1

// Camera (XIAO ESP32S3 Sense official mapping)
#define CAMERA_PIN_PWDN  GPIO_NUM_NC
#define CAMERA_PIN_RESET GPIO_NUM_NC
#define CAMERA_PIN_XCLK  GPIO_NUM_10
#define CAMERA_PIN_SIOD  GPIO_NUM_40
#define CAMERA_PIN_SIOC  GPIO_NUM_39
#define CAMERA_PIN_D7    GPIO_NUM_48
#define CAMERA_PIN_D6    GPIO_NUM_11
#define CAMERA_PIN_D5    GPIO_NUM_12
#define CAMERA_PIN_D4    GPIO_NUM_14
#define CAMERA_PIN_D3    GPIO_NUM_16
#define CAMERA_PIN_D2    GPIO_NUM_18
#define CAMERA_PIN_D1    GPIO_NUM_17
#define CAMERA_PIN_D0    GPIO_NUM_15
#define CAMERA_PIN_VSYNC GPIO_NUM_38
#define CAMERA_PIN_HREF  GPIO_NUM_47
#define CAMERA_PIN_PCLK  GPIO_NUM_13
#define CAMERA_XCLK_FREQ_HZ 20000000

// Grove PIR on XIAO D1 / A1
#define PIR_GPIO GPIO_NUM_2

// Grove HCHO analog output (A0)
#define HCHO_ADC_GPIO GPIO_NUM_1
// HCHO sensor initial warm-up time after boot (ms)
#define HCHO_WARMUP_MS (180LL * 1000LL)
// Calibration-only firmware mode:
// 1 = only run HCHO calibration loop and OLED display, disable voice/app flows.
// 0 = normal xiaozhi firmware behavior.
#define HCHO_CALIBRATION_ONLY 0
#define HCHO_CALIBRATION_REFRESH_MS 1000
// Grove HCHO (WSP2110) official algorithm config:
// ppm = 10 ^ ((log10(Rs/R0) - A) / B)
// Tune HCHO_R0 according to clean-air calibration on your own module.
#define HCHO_ADC_SAMPLE_COUNT 8
#define HCHO_SUPPLY_VOLTAGE 5.0f
// Calibrated from local 10-min clean-air sampling (2026-04-22):
// keep value in this range unless module/potentiometer/wiring changes.
#define HCHO_R0 34.75f
#define HCHO_CURVE_A 0.0827f
#define HCHO_CURVE_B -0.4807f
#define HCHO_MIN_VALID_VOLTAGE 0.02f

// PIR policy: max 3 triggers per day, minimum 6 hours between reports
#define PIR_MAX_TRIGGERS_PER_DAY 3
#define PIR_MIN_INTERVAL_MS (6LL * 60LL * 60LL * 1000LL)

// Environmental alert thresholds and cooldown
#define ENV_ALERT_HCHO_PPM_THRESHOLD 0.10f
#define ENV_ALERT_TEMP_LOW_C 18.0f
#define ENV_ALERT_TEMP_HIGH_C 30.0f
#define ENV_ALERT_HUMIDITY_LOW_PCT 30.0f
#define ENV_ALERT_HUMIDITY_HIGH_PCT 70.0f
#define ENV_ALERT_COOLDOWN_MS (60LL * 60LL * 1000LL)

// Sensor refresh throttle (faster MCP response, lower hardware blocking)
#define ENV_SENSOR_REFRESH_MIN_INTERVAL_MS (1500LL)

// Optional mobile push webhook for abnormal environmental alerts
#define ENV_MOBILE_PUSH_ENABLE 0
#define ENV_MOBILE_PUSH_WEBHOOK_URL ""
#define ENV_MOBILE_PUSH_AUTH_BEARER ""

// Periodic environmental data upload
#if HCHO_CALIBRATION_ONLY
#define ENV_PERIODIC_REPORT_ENABLE 0
#else
#define ENV_PERIODIC_REPORT_ENABLE 1
#endif
#define ENV_PERIODIC_REPORT_INTERVAL_MS (60LL * 1000LL)
#define ENV_PERIODIC_REPORT_URL "http://107.175.236.116:8001/api/report"
#define ENV_PERIODIC_REPORT_AUTH_BEARER "test-123456"
#define ENV_PERIODIC_REPORT_DEVICE_ID ""

// Optional camera explain endpoint fallback (used when cloud capability does not provide vision URL).
#define CAMERA_EXPLAIN_URL "http://107.175.236.116:8001/api/vision"
#define CAMERA_EXPLAIN_AUTH_BEARER "test-123456"

#endif // _BOARD_CONFIG_H_

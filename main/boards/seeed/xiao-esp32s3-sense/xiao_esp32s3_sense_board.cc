#include "wifi_board.h"
#include "codecs/no_audio_codec.h"
#include "config.h"
#include "display/oled_display.h"
#include "led/single_led.h"

#if !HCHO_CALIBRATION_ONLY
#include "application.h"
#include "button.h"
#include "esp32_camera.h"
#include "sensor_hub.h"
#endif

#include <driver/i2c_master.h>
#include <driver/ledc.h>
#include <esp_err.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>
#include <esp_log.h>

#ifdef SH1106
#include <esp_lcd_panel_sh1106.h>
#endif

#define TAG "XiaoEsp32s3Sense"

class XiaoEsp32s3SenseBoard : public WifiBoard {
private:
    i2c_master_bus_handle_t i2c_bus_ = nullptr;
    esp_lcd_panel_io_handle_t panel_io_ = nullptr;
    esp_lcd_panel_handle_t panel_ = nullptr;
    Display* display_ = nullptr;
#if !HCHO_CALIBRATION_ONLY
    Esp32Camera* camera_ = nullptr;
    Button boot_button_;
    SensorHub sensor_hub_;
#endif

    void InitializeI2c() {
        i2c_master_bus_config_t bus_config = {
            // Keep sensor/OLED on I2C1 and reserve SCCB I2C0 for camera.
            .i2c_port = (i2c_port_t)1,
            .sda_io_num = DISPLAY_SDA_PIN,
            .scl_io_num = DISPLAY_SCL_PIN,
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt = 7,
            .intr_priority = 0,
            .trans_queue_depth = 0,
            .flags = {
                .enable_internal_pullup = 1,
            },
        };
        ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &i2c_bus_));
    }

    void InitializeDisplay() {
#if !XIAO_USE_OLED_DISPLAY
        ESP_LOGW(TAG, "OLED disabled by XIAO_USE_OLED_DISPLAY=0, using NoDisplay");
        display_ = new NoDisplay();
        return;
#else
        esp_err_t probe_ret = i2c_master_probe(i2c_bus_, DISPLAY_I2C_ADDR, 50);
        if (probe_ret != ESP_OK) {
            ESP_LOGW(TAG, "OLED not detected at 0x%02X, switching to NoDisplay", DISPLAY_I2C_ADDR);
            display_ = new NoDisplay();
            return;
        }

        esp_lcd_panel_io_i2c_config_t io_config = {
            .dev_addr = DISPLAY_I2C_ADDR,
            .on_color_trans_done = nullptr,
            .user_ctx = nullptr,
            .control_phase_bytes = 1,
            .dc_bit_offset = 6,
            .lcd_cmd_bits = 8,
            .lcd_param_bits = 8,
            .flags = {
                .dc_low_on_data = 0,
                .disable_control_phase = 0,
            },
            .scl_speed_hz = 400 * 1000,
        };

        ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c_v2(i2c_bus_, &io_config, &panel_io_));

        esp_lcd_panel_dev_config_t panel_config = {};
        panel_config.reset_gpio_num = -1;
        panel_config.bits_per_pixel = 1;

        esp_lcd_panel_ssd1306_config_t ssd1306_config = {
            .height = static_cast<uint8_t>(DISPLAY_HEIGHT),
        };
        panel_config.vendor_config = &ssd1306_config;

#ifdef SH1106
        ESP_ERROR_CHECK(esp_lcd_new_panel_sh1106(panel_io_, &panel_config, &panel_));
#else
        ESP_ERROR_CHECK(esp_lcd_new_panel_ssd1306(panel_io_, &panel_config, &panel_));
#endif

        ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_));
        if (esp_lcd_panel_init(panel_) != ESP_OK) {
            ESP_LOGE(TAG, "Failed to initialize OLED panel");
            display_ = new NoDisplay();
            return;
        }
        ESP_ERROR_CHECK(esp_lcd_panel_invert_color(panel_, false));
        ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel_, true));

        display_ = new OledDisplay(panel_io_, panel_, DISPLAY_WIDTH, DISPLAY_HEIGHT,
                                   DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y);
#endif
    }

#if !HCHO_CALIBRATION_ONLY
    void InitializeCamera() {
        camera_config_t camera_config = {};
        camera_config.pin_pwdn = CAMERA_PIN_PWDN;
        camera_config.pin_reset = CAMERA_PIN_RESET;
        camera_config.pin_xclk = CAMERA_PIN_XCLK;
        camera_config.pin_sccb_sda = CAMERA_PIN_SIOD;
        camera_config.pin_sccb_scl = CAMERA_PIN_SIOC;
        camera_config.sccb_i2c_port = (i2c_port_t)0;
        camera_config.pin_d7 = CAMERA_PIN_D7;
        camera_config.pin_d6 = CAMERA_PIN_D6;
        camera_config.pin_d5 = CAMERA_PIN_D5;
        camera_config.pin_d4 = CAMERA_PIN_D4;
        camera_config.pin_d3 = CAMERA_PIN_D3;
        camera_config.pin_d2 = CAMERA_PIN_D2;
        camera_config.pin_d1 = CAMERA_PIN_D1;
        camera_config.pin_d0 = CAMERA_PIN_D0;
        camera_config.pin_vsync = CAMERA_PIN_VSYNC;
        camera_config.pin_href = CAMERA_PIN_HREF;
        camera_config.pin_pclk = CAMERA_PIN_PCLK;
        camera_config.xclk_freq_hz = CAMERA_XCLK_FREQ_HZ;
        camera_config.ledc_timer = LEDC_TIMER_0;
        camera_config.ledc_channel = LEDC_CHANNEL_0;
        camera_config.pixel_format = PIXFORMAT_RGB565;
        camera_config.frame_size = FRAMESIZE_QVGA;
        camera_config.jpeg_quality = 12;
        camera_config.fb_count = 2;
        camera_config.fb_location = CAMERA_FB_IN_PSRAM;
        camera_config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;

        camera_ = new Esp32Camera(camera_config);
        if (camera_ == nullptr) {
            ESP_LOGE(TAG, "Failed to allocate camera instance");
            return;
        }

        // If camera init failed inside Esp32Camera, sensor handle will be null here.
        if (!camera_->SetHMirror(false)) {
            ESP_LOGE(TAG, "Camera is not ready, disabling camera capability");
            delete camera_;
            camera_ = nullptr;
            return;
        }

        camera_->SetVFlip(true);
        if (CAMERA_EXPLAIN_URL[0] != '\0') {
            camera_->SetExplainUrl(CAMERA_EXPLAIN_URL, CAMERA_EXPLAIN_AUTH_BEARER);
            ESP_LOGI(TAG, "Camera explain endpoint preset: %s", CAMERA_EXPLAIN_URL);
        } else {
            ESP_LOGW(TAG, "Camera explain endpoint is empty, self.camera.take_photo may fail");
        }
    }

    void InitializeButtons() {
        boot_button_.OnClick([this]() {
            auto& app = Application::GetInstance();
            if (app.GetDeviceState() == kDeviceStateStarting) {
                EnterWifiConfigMode();
                return;
            }
            app.ToggleChatState();
        });
    }
#endif

public:
#if !HCHO_CALIBRATION_ONLY
    XiaoEsp32s3SenseBoard() : boot_button_(BOOT_BUTTON_GPIO) {
        InitializeI2c();
        InitializeDisplay();
        InitializeCamera();
        InitializeButtons();

        // Avoid display contention during startup; sensor hub still provides MCP and periodic reporting.
        sensor_hub_.Initialize(this, nullptr, i2c_bus_);
        sensor_hub_.RegisterMcpTools();

        ESP_LOGI(TAG, "xiao-esp32s3-sense board initialized");
    }
#else
    XiaoEsp32s3SenseBoard() {
        InitializeI2c();
        InitializeDisplay();
        ESP_LOGI(TAG, "xiao-esp32s3-sense board initialized (HCHO calibration mode)");
    }
#endif

    virtual Led* GetLed() override {
        static SingleLed led(BUILTIN_LED_GPIO);
        return &led;
    }

    virtual AudioCodec* GetAudioCodec() override {
        static NoAudioCodecSimplexPdm audio_codec(
            AUDIO_INPUT_SAMPLE_RATE,
            AUDIO_OUTPUT_SAMPLE_RATE,
            AUDIO_I2S_SPK_GPIO_BCLK,
            AUDIO_I2S_SPK_GPIO_LRCK,
            AUDIO_I2S_SPK_GPIO_DOUT,
            AUDIO_I2S_MIC_GPIO_SCK,
            AUDIO_I2S_MIC_GPIO_DIN);
        return &audio_codec;
    }

    virtual Display* GetDisplay() override {
        return display_;
    }

    virtual Camera* GetCamera() override {
#if HCHO_CALIBRATION_ONLY
        return nullptr;
#else
        return camera_;
#endif
    }

    virtual void SetPowerSaveLevel(PowerSaveLevel level) override {
        (void)level;
        // Keep Wi-Fi in performance mode to reduce round-trip latency for voice chat.
        WifiBoard::SetPowerSaveLevel(PowerSaveLevel::PERFORMANCE);
    }
};

DECLARE_BOARD(XiaoEsp32s3SenseBoard);

#include <esp_log.h>
#include <esp_err.h>
#include <nvs.h>
#include <nvs_flash.h>
#include <esp_timer.h>
#include <esp_adc/adc_oneshot.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "application.h"
#include "board.h"
#include "display.h"
#include "boards/seeed/xiao-esp32s3-sense/config.h"

#define TAG "main"

#if HCHO_CALIBRATION_ONLY
static bool ReadHchoSample(adc_oneshot_unit_handle_t adc_handle,
                           adc_channel_t adc_channel,
                           int* adc_raw,
                           float* adc_voltage,
                           float* hcho_rs,
                           float* hcho_ratio,
                           float* hcho_ppm) {
    int valid_count = 0;
    int raw_sum = 0;
    for (int i = 0; i < HCHO_ADC_SAMPLE_COUNT; ++i) {
        int raw_sample = 0;
        if (adc_oneshot_read(adc_handle, adc_channel, &raw_sample) == ESP_OK && raw_sample > 0) {
            raw_sum += raw_sample;
            ++valid_count;
        }
    }
    if (valid_count <= 0) {
        return false;
    }

    const float raw = static_cast<float>(raw_sum) / static_cast<float>(valid_count);
    const float voltage = (raw * 3.3f) / 4095.0f;
    if (voltage <= HCHO_MIN_VALID_VOLTAGE || voltage >= HCHO_SUPPLY_VOLTAGE) {
        return false;
    }

    const float rs = std::max(0.0f, (HCHO_SUPPLY_VOLTAGE / voltage) - 1.0f);
    const float r0 = std::max(0.001f, HCHO_R0);
    const float ratio = rs / r0;
    if (ratio <= 0.0f) {
        return false;
    }

    float ppm = std::pow(10.0f, (std::log10(ratio) - HCHO_CURVE_A) / HCHO_CURVE_B);
    if (!std::isfinite(ppm) || ppm < 0.0f) {
        return false;
    }
    ppm = std::max(0.0f, std::min(ppm, 1000.0f));

    if (adc_raw != nullptr) {
        *adc_raw = static_cast<int>(std::round(raw));
    }
    if (adc_voltage != nullptr) {
        *adc_voltage = voltage;
    }
    if (hcho_rs != nullptr) {
        *hcho_rs = rs;
    }
    if (hcho_ratio != nullptr) {
        *hcho_ratio = ratio;
    }
    if (hcho_ppm != nullptr) {
        *hcho_ppm = std::round(ppm * 1000.0f) / 1000.0f;
    }
    return true;
}
#endif

extern "C" void app_main(void)
{
    // Initialize NVS flash for WiFi configuration
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "Erasing NVS flash to fix corruption");
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

#if !HCHO_CALIBRATION_ONLY
    auto& app = Application::GetInstance();
    app.Initialize();
    app.Run();
#else
    Board& board = Board::GetInstance();
    Display* display = board.GetDisplay();
    if (display != nullptr) {
        display->SetupUI();
        display->SetStatus("HCHO CAL");
        display->SetChatMessage("system", "甲醛校准模式启动...");
    }

    adc_unit_t unit = ADC_UNIT_1;
    adc_channel_t channel = ADC_CHANNEL_0;
    esp_err_t io_ret = adc_oneshot_io_to_channel(HCHO_ADC_GPIO, &unit, &channel);
    if (io_ret != ESP_OK || unit != ADC_UNIT_1) {
        ESP_LOGE(TAG, "HCHO ADC mapping failed on GPIO %d", static_cast<int>(HCHO_ADC_GPIO));
        if (display != nullptr) {
            display->SetChatMessage("system", "甲醛ADC映射失败，请检查A0(GPIO1)接线");
        }
        while (true) {
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }

    adc_oneshot_unit_handle_t adc_handle = nullptr;
    adc_oneshot_unit_init_cfg_t unit_cfg = {
        .unit_id = unit,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_cfg, &adc_handle));

    adc_oneshot_chan_cfg_t chan_cfg = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc_handle, channel, &chan_cfg));

    const int64_t warmup_start_ms = esp_timer_get_time() / 1000;
    ESP_LOGI(TAG, "HCHO calibration loop started on GPIO %d", static_cast<int>(HCHO_ADC_GPIO));

    while (true) {
        const int64_t now_ms = esp_timer_get_time() / 1000;
        const int64_t warmup_remaining_ms = std::max<int64_t>(0, HCHO_WARMUP_MS - (now_ms - warmup_start_ms));
        const int warmup_sec = static_cast<int>((warmup_remaining_ms + 999) / 1000);

        int adc_raw = 0;
        float adc_voltage = 0.0f;
        float hcho_rs = 0.0f;
        float hcho_ratio = 0.0f;
        float hcho_ppm = 0.0f;
        const bool sample_ok = ReadHchoSample(adc_handle, channel, &adc_raw, &adc_voltage, &hcho_rs, &hcho_ratio, &hcho_ppm);

        char status_line[96];
        char chat_line[160];
        if (!sample_ok) {
            std::snprintf(status_line, sizeof(status_line), "HCHO ERR W:%ds", warmup_sec);
            std::snprintf(chat_line, sizeof(chat_line), "CHK A0(GPIO1) 5V GND");
            ESP_LOGW(TAG, "HCHO sample failed, warmup=%ds", warmup_sec);
        } else {
            std::snprintf(status_line, sizeof(status_line), "HCHO %.3f W:%ds", hcho_ppm, warmup_sec);
            std::snprintf(chat_line, sizeof(chat_line),
                          "R:%d V:%.3f Q:%.3f", adc_raw, adc_voltage, hcho_ratio);
            ESP_LOGI(TAG, "HCHO raw=%d voltage=%.3fV Rs=%.2f Rs/R0=%.3f ppm=%.3f warmup=%ds",
                     adc_raw, adc_voltage, hcho_rs, hcho_ratio, hcho_ppm, warmup_sec);
        }

        if (display != nullptr) {
            display->SetStatus(status_line);
            display->SetChatMessage("system", chat_line);
        }
        vTaskDelay(pdMS_TO_TICKS(HCHO_CALIBRATION_REFRESH_MS));
    }
#endif
}

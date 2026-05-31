#include "sensor_hub.h"

#include "application.h"
#include "assets/lang_config.h"
#include "board.h"
#include "config.h"
#include "display.h"
#include "mcp_server.h"
#include "wifi_manager.h"

#include <driver/gpio.h>
#include <esp_log.h>
#include <rom/ets_sys.h>
#include <esp_timer.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <utility>
#include <vector>

extern "C" {
#include "bme68x.h"
}

namespace {
constexpr const char* kTag = "XiaoSensorHub";
constexpr int kPirPollMs = 200;
constexpr int kStartupRetryMs = 1000;
constexpr int kI2cTimeoutMs = 120;
constexpr uint16_t kBmeHeaterTempC = 300;
constexpr uint16_t kBmeHeaterDurMs = 100;

bool ContainsAny(const std::string& text, std::initializer_list<const char*> patterns) {
    for (const char* p : patterns) {
        if (p != nullptr && *p != '\0' && text.find(p) != std::string::npos) {
            return true;
        }
    }
    return false;
}
} // namespace

void SensorHub::Initialize(Board* board, Display* display, i2c_master_bus_handle_t i2c_bus) {
    board_ = board;
    display_ = display;

    setenv("TZ", "CST-8", 1);
    tzset();

    InitBme680(i2c_bus);

    if (PIR_GPIO != GPIO_NUM_NC) {
        gpio_config_t pir_cfg = {
            .pin_bit_mask = (1ULL << PIR_GPIO),
            .mode = GPIO_MODE_INPUT,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        ESP_ERROR_CHECK(gpio_config(&pir_cfg));
        ESP_LOGI(kTag, "PIR input ready on GPIO %d", static_cast<int>(PIR_GPIO));
    }

    if (HCHO_ADC_GPIO != GPIO_NUM_NC) {
        adc_unit_t unit = ADC_UNIT_1;
        adc_channel_t channel = ADC_CHANNEL_0;
        esp_err_t io_ret = adc_oneshot_io_to_channel(HCHO_ADC_GPIO, &unit, &channel);
        if (io_ret == ESP_OK && unit == ADC_UNIT_1) {
            adc_oneshot_unit_init_cfg_t unit_cfg = {
                .unit_id = unit,
                .ulp_mode = ADC_ULP_MODE_DISABLE,
            };
            if (adc_oneshot_new_unit(&unit_cfg, &adc_handle_) == ESP_OK) {
                adc_oneshot_chan_cfg_t chan_cfg = {
                    .atten = ADC_ATTEN_DB_12,
                    .bitwidth = ADC_BITWIDTH_DEFAULT,
                };
                if (adc_oneshot_config_channel(adc_handle_, channel, &chan_cfg) == ESP_OK) {
                    adc_channel_ = channel;
                    adc_ready_ = true;
                    hcho_warmup_start_ms_ = esp_timer_get_time() / 1000;
                    hcho_warmup_remaining_ms_ = HCHO_WARMUP_MS;
                    ESP_LOGI(kTag, "HCHO ADC ready on GPIO %d", static_cast<int>(HCHO_ADC_GPIO));
                }
            }
        }
        if (!adc_ready_) {
            ESP_LOGW(kTag, "HCHO ADC init failed on GPIO %d", static_cast<int>(HCHO_ADC_GPIO));
        }
    }

    xTaskCreate(PirTaskEntry, "xiao_pir_task", 4096, this, 2, &pir_task_);
}

void SensorHub::RegisterMcpTools() {
    auto& mcp_server = McpServer::GetInstance();

    mcp_server.AddTool(
        "self.sensor.refresh",
        "Refresh environmental sensor data.",
        PropertyList(),
        [this](const PropertyList&) -> ReturnValue {
            Refresh();
            return BuildJson();
        });

    mcp_server.AddTool(
        "self.sensor.replay",
        "Replay latest environmental summary for speech.",
        PropertyList(),
        [this](const PropertyList&) -> ReturnValue {
            return BuildReportText();
        });

    mcp_server.AddTool(
        "self.sensor.refresh_replay",
        "Refresh then replay the summary.",
        PropertyList(),
        [this](const PropertyList&) -> ReturnValue {
            Refresh();
            return BuildReportText();
        });

    mcp_server.AddTool(
        "self.sensor.route_intent",
        "Route user intent to refresh/replay/refresh_replay/none.",
        PropertyList({ Property("text", kPropertyTypeString) }),
        [this](const PropertyList& properties) -> ReturnValue {
            return RouteIntent(properties["text"].value<std::string>());
        });

    mcp_server.AddTool(
        "self.sensor.get_latest",
        "Get latest sensor JSON payload.",
        PropertyList(),
        [this](const PropertyList&) -> ReturnValue {
            return BuildJson();
        });
}

bool SensorHub::Refresh() {
    bool ok = false;
    bool should_env_alert = false;
    std::string alert_text;
    std::string report_text;
    time_t alert_ts = 0;

    {
        std::lock_guard<std::mutex> lock(mutex_);
        ok = RefreshLocked();
        should_env_alert = CollectEnvAlertLocked(esp_timer_get_time() / 1000, alert_text, report_text);
        alert_ts = last_refresh_ts_;
    }

    if (should_env_alert) {
        EmitEnvAlert(alert_text, report_text, alert_ts);
    }
    return ok;
}

std::string SensorHub::BuildReportText() {
    std::lock_guard<std::mutex> lock(mutex_);
    return BuildReportTextLocked();
}

std::string SensorHub::BuildReportTextLocked() {
    const bool hcho_warming = adc_ready_ && hcho_warmup_remaining_ms_ > 0;
    if (!has_hcho_ && !has_bme680_ && !has_chip_temp_ && !hcho_warming) {
        return "Sensor data is not ready yet, please refresh.";
    }

    const bool wifi_connected = WifiManager::GetInstance().IsConnected();
    const bool camera_ready = (board_ != nullptr && board_->GetCamera() != nullptr);
    std::string text = "Updated at ";
    text += FormatLocalTime(last_refresh_ts_);
    text += ". ";

    if (has_bme680_) {
        char temp_buf[24];
        char hum_buf[24];
        char pres_buf[24];
        char gas_buf[24];
        snprintf(temp_buf, sizeof(temp_buf), "%.2f", bme_temp_c_);
        snprintf(hum_buf, sizeof(hum_buf), "%.2f", bme_humidity_pct_);
        snprintf(pres_buf, sizeof(pres_buf), "%.2f", bme_pressure_hpa_);
        snprintf(gas_buf, sizeof(gas_buf), "%.2f", bme_gas_kohm_);

        text += "Temp ";
        text += temp_buf;
        text += " C, humidity ";
        text += hum_buf;
        text += " %, pressure ";
        text += pres_buf;
        text += " hPa, gas ";
        text += gas_buf;
        text += " kOhm. ";
    }

    if (has_hcho_) {
        char hcho_buf[24];
        snprintf(hcho_buf, sizeof(hcho_buf), "%.2f", hcho_ppm_);
        text += "HCHO ";
        text += hcho_buf;
        text += " ppm. ";
    } else if (hcho_warming) {
        const int remain_sec = static_cast<int>((hcho_warmup_remaining_ms_ + 999) / 1000);
        text += "HCHO sensor warming up, about ";
        text += std::to_string(remain_sec);
        text += "s remaining. ";
    }

    if (has_chip_temp_) {
        char chip_temp_buf[24];
        snprintf(chip_temp_buf, sizeof(chip_temp_buf), "%.1f", chip_temp_c_);
        text += "Chip ";
        text += chip_temp_buf;
        text += " C. ";
    }

    text += "PIR today ";
    text += std::to_string(pir_trigger_count_today_);
    text += ". WiFi ";
    text += wifi_connected ? "connected" : "not connected";
    text += ". Camera ";
    text += camera_ready ? "ready" : "not ready";
    text += ".";
    return text;
}

std::string SensorHub::BuildEnvAlertTextLocked() const {
    if (!has_hcho_ && !has_bme680_) {
        return "";
    }

    std::vector<std::string> reasons;
    char buf[96];

    if (has_hcho_ && hcho_ppm_ >= ENV_ALERT_HCHO_PPM_THRESHOLD) {
        snprintf(buf, sizeof(buf), "HCHO %.2f exceeds threshold %.2f ppm", hcho_ppm_, ENV_ALERT_HCHO_PPM_THRESHOLD);
        reasons.emplace_back(buf);
    }
    if (has_bme680_) {
        if (bme_temp_c_ < ENV_ALERT_TEMP_LOW_C) {
            snprintf(buf, sizeof(buf), "Temperature %.2f below %.2f C", bme_temp_c_, ENV_ALERT_TEMP_LOW_C);
            reasons.emplace_back(buf);
        } else if (bme_temp_c_ > ENV_ALERT_TEMP_HIGH_C) {
            snprintf(buf, sizeof(buf), "Temperature %.2f above %.2f C", bme_temp_c_, ENV_ALERT_TEMP_HIGH_C);
            reasons.emplace_back(buf);
        }

        if (bme_humidity_pct_ < ENV_ALERT_HUMIDITY_LOW_PCT) {
            snprintf(buf, sizeof(buf), "Humidity %.2f below %.2f %%", bme_humidity_pct_, ENV_ALERT_HUMIDITY_LOW_PCT);
            reasons.emplace_back(buf);
        } else if (bme_humidity_pct_ > ENV_ALERT_HUMIDITY_HIGH_PCT) {
            snprintf(buf, sizeof(buf), "Humidity %.2f above %.2f %%", bme_humidity_pct_, ENV_ALERT_HUMIDITY_HIGH_PCT);
            reasons.emplace_back(buf);
        }
    }

    if (reasons.empty()) {
        return "";
    }

    std::string text = "Environment alert: ";
    for (size_t i = 0; i < reasons.size(); ++i) {
        if (i > 0) {
            text += "; ";
        }
        text += reasons[i];
    }
    return text;
}

bool SensorHub::CollectEnvAlertLocked(int64_t now_ms, std::string& alert_text, std::string& report_text) {
    const std::string threshold_text = BuildEnvAlertTextLocked();
    if (threshold_text.empty()) {
        return false;
    }
    if (last_env_alert_ms_ > 0 && (now_ms - last_env_alert_ms_) < ENV_ALERT_COOLDOWN_MS) {
        return false;
    }

    last_env_alert_ms_ = now_ms;
    alert_text = threshold_text;
    report_text = BuildReportTextLocked();
    return true;
}

void SensorHub::EmitEnvAlert(const std::string& alert_text, const std::string& report_text, time_t alert_ts) {
    Application::GetInstance().Schedule([this, alert_text]() {
        Application::GetInstance().Alert(
            "env alert",
            alert_text.c_str(),
            "triangle_exclamation",
            Lang::Sounds::OGG_VIBRATION);
        if (display_ != nullptr) {
            display_->ShowNotification(alert_text.c_str(), 8000);
            display_->SetChatMessage("system", alert_text.c_str());
        }
    });
    PushMobileAlert(alert_text, report_text, alert_ts);
}

void SensorHub::PushMobileAlert(const std::string& alert_text, const std::string& report_text, time_t alert_ts) {
#if ENV_MOBILE_PUSH_ENABLE
    if (!WifiManager::GetInstance().IsConnected()) {
        return;
    }
    if (board_ == nullptr || board_->GetNetwork() == nullptr) {
        return;
    }
    if (ENV_MOBILE_PUSH_WEBHOOK_URL[0] == '\0') {
        return;
    }

    auto http = board_->GetNetwork()->CreateHttp(2);
    if (http == nullptr) {
        return;
    }

    cJSON* root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "type", "env_alert");
    cJSON_AddStringToObject(root, "time", FormatLocalTime(alert_ts).c_str());
    cJSON_AddStringToObject(root, "alert", alert_text.c_str());
    cJSON_AddStringToObject(root, "report", report_text.c_str());
    cJSON_AddStringToObject(root, "device_uuid", board_->GetUuid().c_str());
    char* payload_raw = cJSON_PrintUnformatted(root);
    std::string payload = payload_raw ? payload_raw : "{}";
    cJSON_free(payload_raw);
    cJSON_Delete(root);

    http->SetHeader("Content-Type", "application/json");
    if (ENV_MOBILE_PUSH_AUTH_BEARER[0] != '\0') {
        http->SetHeader("Authorization", std::string("Bearer ") + ENV_MOBILE_PUSH_AUTH_BEARER);
    }
    http->SetContent(std::move(payload));
    if (!http->Open("POST", ENV_MOBILE_PUSH_WEBHOOK_URL)) {
        ESP_LOGW(kTag, "mobile push open failed");
        return;
    }
    int status_code = http->GetStatusCode();
    std::string response = http->ReadAll();
    http->Close();
    ESP_LOGI(kTag, "mobile push status=%d resp=%s", status_code, response.c_str());
#else
    (void)alert_text;
    (void)report_text;
    (void)alert_ts;
#endif
}

std::string SensorHub::BuildPeriodicReportPayloadLocked() const {
#if ENV_PERIODIC_REPORT_ENABLE
    cJSON* root = cJSON_CreateObject();
    const std::string uuid = board_ ? board_->GetUuid() : "";
    const char* device_id = (ENV_PERIODIC_REPORT_DEVICE_ID[0] != '\0') ? ENV_PERIODIC_REPORT_DEVICE_ID : uuid.c_str();
    cJSON_AddStringToObject(root, "device_id", device_id);
    cJSON_AddStringToObject(root, "time", BuildUtcIsoTime(last_refresh_ts_).c_str());

    cJSON_AddBoolToObject(root, "bme680_ready", has_bme680_);
    cJSON_AddBoolToObject(root, "hcho_ready", has_hcho_);
    cJSON_AddNumberToObject(root, "hcho_warmup_remaining_ms", static_cast<double>(hcho_warmup_remaining_ms_));
    cJSON_AddBoolToObject(root, "hcho_adc_sample_ok", hcho_adc_sample_ok_);
    cJSON_AddNumberToObject(root, "hcho_adc_raw", hcho_adc_sample_ok_ ? hcho_adc_raw_ : 0);
    cJSON_AddNumberToObject(root, "hcho_adc_voltage", hcho_adc_sample_ok_ ? hcho_adc_voltage_ : 0.0);
    cJSON_AddNumberToObject(root, "hcho_rs", hcho_adc_sample_ok_ ? hcho_rs_ : 0.0);
    cJSON_AddNumberToObject(root, "hcho_rs_r0", hcho_adc_sample_ok_ ? hcho_rs_r0_ : 0.0);
    cJSON_AddStringToObject(root, "hcho_formula", "official_rs_r0");
    cJSON_AddBoolToObject(root, "chip_temp_ready", has_chip_temp_);

    cJSON_AddNumberToObject(root, "temperature", has_bme680_ ? bme_temp_c_ : 0.0);
    cJSON_AddNumberToObject(root, "humidity", has_bme680_ ? bme_humidity_pct_ : 0.0);
    cJSON_AddNumberToObject(root, "pressure", has_bme680_ ? bme_pressure_hpa_ : 0.0);
    cJSON_AddNumberToObject(root, "gas_kohm", has_bme680_ ? bme_gas_kohm_ : 0.0);
    cJSON_AddNumberToObject(root, "hcho", has_hcho_ ? hcho_ppm_ : 0.0);
    cJSON_AddNumberToObject(root, "chip_temp_c", has_chip_temp_ ? chip_temp_c_ : 0.0);
    cJSON_AddNumberToObject(root, "pir_count_today", pir_trigger_count_today_);
    cJSON_AddNumberToObject(root, "refresh_count", refresh_count_);

    char* payload_raw = cJSON_PrintUnformatted(root);
    std::string payload = payload_raw ? payload_raw : "{}";
    cJSON_free(payload_raw);
    cJSON_Delete(root);
    return payload;
#else
    return "";
#endif
}

void SensorHub::PushPeriodicReport(const std::string& payload_json) {
#if ENV_PERIODIC_REPORT_ENABLE
    if (payload_json.empty()) {
        return;
    }
    if (!WifiManager::GetInstance().IsConnected()) {
        return;
    }
    if (board_ == nullptr || board_->GetNetwork() == nullptr) {
        return;
    }
    if (ENV_PERIODIC_REPORT_URL[0] == '\0') {
        return;
    }

    auto http = board_->GetNetwork()->CreateHttp(2);
    if (http == nullptr) {
        return;
    }

    http->SetHeader("Content-Type", "application/json");
    if (ENV_PERIODIC_REPORT_AUTH_BEARER[0] != '\0') {
        http->SetHeader("Authorization", std::string("Bearer ") + ENV_PERIODIC_REPORT_AUTH_BEARER);
    }
    std::string payload = payload_json;
    http->SetContent(std::move(payload));
    if (!http->Open("POST", ENV_PERIODIC_REPORT_URL)) {
        ESP_LOGW(kTag, "periodic report open failed");
        return;
    }
    int status_code = http->GetStatusCode();
    std::string response = http->ReadAll();
    http->Close();
    ESP_LOGI(kTag, "periodic report status=%d resp=%s", status_code, response.c_str());
#else
    (void)payload_json;
#endif
}

cJSON* SensorHub::BuildJson() {
    std::lock_guard<std::mutex> lock(mutex_);

    auto* env = cJSON_CreateObject();
    cJSON_AddNumberToObject(env, "refresh_count", refresh_count_);
    cJSON_AddStringToObject(env, "time", FormatLocalTime(last_refresh_ts_).c_str());

    cJSON_AddBoolToObject(env, "bme680_ready", has_bme680_);
    if (has_bme680_) {
        cJSON_AddNumberToObject(env, "temperature_c", bme_temp_c_);
        cJSON_AddNumberToObject(env, "humidity_pct", bme_humidity_pct_);
        cJSON_AddNumberToObject(env, "pressure_hpa", bme_pressure_hpa_);
        cJSON_AddNumberToObject(env, "gas_kohm", bme_gas_kohm_);
    }

    cJSON_AddBoolToObject(env, "hcho_ready", has_hcho_);
    cJSON_AddNumberToObject(env, "hcho_warmup_remaining_ms", static_cast<double>(hcho_warmup_remaining_ms_));
    cJSON_AddBoolToObject(env, "hcho_adc_sample_ok", hcho_adc_sample_ok_);
    cJSON_AddNumberToObject(env, "hcho_adc_raw", hcho_adc_sample_ok_ ? hcho_adc_raw_ : 0);
    cJSON_AddNumberToObject(env, "hcho_adc_voltage", hcho_adc_sample_ok_ ? hcho_adc_voltage_ : 0.0);
    cJSON_AddNumberToObject(env, "hcho_rs", hcho_adc_sample_ok_ ? hcho_rs_ : 0.0);
    cJSON_AddNumberToObject(env, "hcho_rs_r0", hcho_adc_sample_ok_ ? hcho_rs_r0_ : 0.0);
    cJSON_AddStringToObject(env, "hcho_formula", "official_rs_r0");
    if (has_hcho_) {
        cJSON_AddNumberToObject(env, "hcho_ppm", hcho_ppm_);
    }

    cJSON_AddBoolToObject(env, "chip_temp_ready", has_chip_temp_);
    if (has_chip_temp_) {
        cJSON_AddNumberToObject(env, "chip_temp_c", chip_temp_c_);
    }
    cJSON_AddBoolToObject(env, "wifi_connected", WifiManager::GetInstance().IsConnected());
    cJSON_AddBoolToObject(env, "camera_ready", board_ != nullptr && board_->GetCamera() != nullptr);

    cJSON_AddNumberToObject(env, "pir_count_today", pir_trigger_count_today_);
    cJSON_AddNumberToObject(env, "pir_max_per_day", PIR_MAX_TRIGGERS_PER_DAY);
    cJSON_AddNumberToObject(env, "pir_min_interval_ms", PIR_MIN_INTERVAL_MS);
    cJSON_AddBoolToObject(env, "boot_report_done", boot_report_done_);
    cJSON_AddNumberToObject(env, "env_alert_last_ms", static_cast<double>(last_env_alert_ms_));
    cJSON_AddNumberToObject(env, "env_alert_cooldown_ms", ENV_ALERT_COOLDOWN_MS);
    cJSON_AddNumberToObject(env, "env_alert_hcho_ppm_threshold", ENV_ALERT_HCHO_PPM_THRESHOLD);
    cJSON_AddNumberToObject(env, "env_alert_temp_low_c", ENV_ALERT_TEMP_LOW_C);
    cJSON_AddNumberToObject(env, "env_alert_temp_high_c", ENV_ALERT_TEMP_HIGH_C);
    cJSON_AddNumberToObject(env, "env_alert_humidity_low_pct", ENV_ALERT_HUMIDITY_LOW_PCT);
    cJSON_AddNumberToObject(env, "env_alert_humidity_high_pct", ENV_ALERT_HUMIDITY_HIGH_PCT);
    cJSON_AddNumberToObject(env, "env_sensor_refresh_min_interval_ms", ENV_SENSOR_REFRESH_MIN_INTERVAL_MS);
    cJSON_AddNumberToObject(env, "sensor_hw_last_ms", static_cast<double>(last_hw_refresh_ms_));
#if ENV_MOBILE_PUSH_ENABLE
    cJSON_AddBoolToObject(env, "env_mobile_push_enabled", ENV_MOBILE_PUSH_WEBHOOK_URL[0] != '\0');
#else
    cJSON_AddBoolToObject(env, "env_mobile_push_enabled", false);
#endif
#if ENV_PERIODIC_REPORT_ENABLE
    cJSON_AddBoolToObject(env, "env_periodic_report_enabled", ENV_PERIODIC_REPORT_URL[0] != '\0');
    cJSON_AddNumberToObject(env, "env_periodic_report_interval_ms", ENV_PERIODIC_REPORT_INTERVAL_MS);
#else
    cJSON_AddBoolToObject(env, "env_periodic_report_enabled", false);
    cJSON_AddNumberToObject(env, "env_periodic_report_interval_ms", 0);
#endif
    cJSON_AddNumberToObject(env, "env_periodic_last_ms", static_cast<double>(last_periodic_report_ms_));
    return env;
}

void SensorHub::PirTaskEntry(void* arg) {
    auto* self = static_cast<SensorHub*>(arg);

    while (true) {
        self->PollPirOnce();

        if (!self->boot_report_done_) {
            bool should_notify = false;
            std::string startup_text;
            bool should_env_alert = false;
            std::string env_alert_text;
            std::string env_report_text;
            time_t env_alert_ts = 0;
            {
                std::lock_guard<std::mutex> lock(self->mutex_);
                self->RefreshLocked();
                should_env_alert = self->CollectEnvAlertLocked(esp_timer_get_time() / 1000, env_alert_text, env_report_text);
                env_alert_ts = self->last_refresh_ts_;
                if (self->has_hcho_) {
                    self->boot_report_done_ = true;
                    char hcho_buf[24];
                    snprintf(hcho_buf, sizeof(hcho_buf), "%.2f", self->hcho_ppm_);
                    startup_text = "boot ready, hcho ";
                    startup_text += hcho_buf;
                    startup_text += " ppm";
                    should_notify = true;
                } else if (self->adc_ready_ && self->hcho_warmup_remaining_ms_ > 0) {
                    self->boot_report_done_ = true;
                    const int remain_sec = static_cast<int>((self->hcho_warmup_remaining_ms_ + 999) / 1000);
                    startup_text = "boot ready, hcho warming up ";
                    startup_text += std::to_string(remain_sec);
                    startup_text += "s";
                    should_notify = true;
                }
            }

            if (should_notify) {
                Application::GetInstance().Schedule([self, startup_text]() {
                    if (self->display_ != nullptr) {
                        self->display_->ShowNotification("boot report ready", 3000);
                        self->display_->SetChatMessage("system", startup_text.c_str());
                    }
                });
            }
            if (should_env_alert) {
                self->EmitEnvAlert(env_alert_text, env_report_text, env_alert_ts);
            }
        }

#if ENV_PERIODIC_REPORT_ENABLE
        bool should_periodic_report = false;
        std::string periodic_payload;
        {
            const int64_t now_ms = esp_timer_get_time() / 1000;
            std::lock_guard<std::mutex> lock(self->mutex_);
            if (ENV_PERIODIC_REPORT_URL[0] != '\0' &&
                (self->last_periodic_report_ms_ <= 0 ||
                 (now_ms - self->last_periodic_report_ms_) >= ENV_PERIODIC_REPORT_INTERVAL_MS)) {
                self->RefreshLocked();
                self->last_periodic_report_ms_ = now_ms;
                periodic_payload = self->BuildPeriodicReportPayloadLocked();
                should_periodic_report = !periodic_payload.empty();
            }
        }
        if (should_periodic_report) {
            self->PushPeriodicReport(periodic_payload);
        }
#endif

        vTaskDelay(pdMS_TO_TICKS(self->boot_report_done_ ? kPirPollMs : kStartupRetryMs));
    }
}

bool SensorHub::RefreshLocked() {
    const int64_t now_ms = esp_timer_get_time() / 1000;
    // Fast path for MCP/UI calls: return cached values inside throttle window.
    if (last_hw_refresh_ms_ > 0 &&
        (now_ms - last_hw_refresh_ms_) < ENV_SENSOR_REFRESH_MIN_INTERVAL_MS &&
        (has_hcho_ || has_chip_temp_ || has_bme680_)) {
        ++refresh_count_;
        return true;
    }

    last_refresh_ts_ = time(nullptr);
    ++refresh_count_;

    float bme_temp_c = 0.0f;
    float bme_humidity_pct = 0.0f;
    float bme_pressure_hpa = 0.0f;
    float bme_gas_kohm = 0.0f;
    has_bme680_ = ReadBme680Forced(bme_temp_c, bme_humidity_pct, bme_pressure_hpa, bme_gas_kohm);
    if (has_bme680_) {
        bme_temp_c_ = bme_temp_c;
        bme_humidity_pct_ = bme_humidity_pct;
        bme_pressure_hpa_ = bme_pressure_hpa;
        bme_gas_kohm_ = bme_gas_kohm;
    }

    float chip_temp = 0.0f;
    has_chip_temp_ = (board_ != nullptr) && board_->GetTemperature(chip_temp);
    if (has_chip_temp_) {
        chip_temp_c_ = chip_temp;
    }

    float hcho_ppm = 0.0f;
    int hcho_adc_raw = 0;
    float hcho_adc_voltage = 0.0f;
    float hcho_rs = 0.0f;
    float hcho_rs_r0 = 0.0f;
    const bool hcho_sample_ok = ReadHchoPpm(hcho_ppm, &hcho_adc_raw, &hcho_adc_voltage, &hcho_rs, &hcho_rs_r0);
    hcho_adc_sample_ok_ = hcho_sample_ok;
    hcho_adc_raw_ = hcho_adc_sample_ok_ ? hcho_adc_raw : 0;
    hcho_adc_voltage_ = hcho_adc_sample_ok_ ? hcho_adc_voltage : 0.0f;
    hcho_rs_ = hcho_adc_sample_ok_ ? hcho_rs : 0.0f;
    hcho_rs_r0_ = hcho_adc_sample_ok_ ? hcho_rs_r0 : 0.0f;
    const bool hcho_warming = IsHchoWarmupLocked(now_ms, &hcho_warmup_remaining_ms_);
    has_hcho_ = hcho_sample_ok && !hcho_warming;
    if (has_hcho_) {
        hcho_ppm_ = hcho_ppm;
    }

    last_hw_refresh_ms_ = now_ms;
    return has_hcho_ || has_chip_temp_ || has_bme680_ || (adc_ready_ && hcho_warmup_remaining_ms_ > 0);
}

bool SensorHub::ReadHchoPpm(float& ppm, int* adc_raw, float* adc_voltage, float* hcho_rs, float* hcho_rs_r0) {
    if (!adc_ready_ || adc_handle_ == nullptr) {
        return false;
    }

    int valid_count = 0;
    int raw_sum = 0;
    for (int i = 0; i < HCHO_ADC_SAMPLE_COUNT; ++i) {
        int raw_sample = 0;
        if (adc_oneshot_read(adc_handle_, adc_channel_, &raw_sample) == ESP_OK && raw_sample > 0) {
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

    float estimated_ppm = std::pow(10.0f, (std::log10(ratio) - HCHO_CURVE_A) / HCHO_CURVE_B);
    if (!std::isfinite(estimated_ppm) || estimated_ppm < 0.0f) {
        return false;
    }
    estimated_ppm = std::max(0.0f, std::min(estimated_ppm, 1000.0f));

    if (adc_raw != nullptr) {
        *adc_raw = static_cast<int>(std::round(raw));
    }
    if (adc_voltage != nullptr) {
        *adc_voltage = voltage;
    }
    if (hcho_rs != nullptr) {
        *hcho_rs = rs;
    }
    if (hcho_rs_r0 != nullptr) {
        *hcho_rs_r0 = ratio;
    }
    ppm = std::round(estimated_ppm * 100.0f) / 100.0f;
    return true;
}

bool SensorHub::IsHchoWarmupLocked(int64_t now_ms, int64_t* remaining_ms) const {
    if (!adc_ready_ || HCHO_WARMUP_MS <= 0) {
        if (remaining_ms != nullptr) {
            *remaining_ms = 0;
        }
        return false;
    }

    const int64_t elapsed = now_ms - hcho_warmup_start_ms_;
    const int64_t remain = std::max<int64_t>(0, HCHO_WARMUP_MS - elapsed);
    if (remaining_ms != nullptr) {
        *remaining_ms = remain;
    }
    return remain > 0;
}

bool SensorHub::InitBme680(i2c_master_bus_handle_t i2c_bus) {
    if (i2c_bus == nullptr) {
        ESP_LOGW(kTag, "BME680 disabled because I2C bus is null");
        return false;
    }

    const uint8_t candidate_addrs[] = {BME68X_I2C_ADDR_LOW, BME68X_I2C_ADDR_HIGH};
    for (uint8_t addr : candidate_addrs) {
        i2c_master_dev_handle_t candidate_dev = nullptr;
        i2c_device_config_t cfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = addr,
            .scl_speed_hz = 400 * 1000,
            .scl_wait_us = 0,
            .flags = {
                .disable_ack_check = 0,
            },
        };

        if (i2c_master_bus_add_device(i2c_bus, &cfg, &candidate_dev) != ESP_OK || candidate_dev == nullptr) {
            continue;
        }

        uint8_t chip_id = 0;
        const uint8_t id_reg = BME68X_REG_CHIP_ID;
        esp_err_t read_ret = i2c_master_transmit_receive(candidate_dev, &id_reg, 1, &chip_id, 1, kI2cTimeoutMs);
        if (read_ret == ESP_OK && chip_id == BME68X_CHIP_ID) {
            bme_i2c_dev_ = candidate_dev;
            bme_addr_ = addr;
            bme_ready_ = true;
            ESP_LOGI(kTag, "BME680 ready at 0x%02X", static_cast<unsigned>(addr));
            return true;
        }

        i2c_master_bus_rm_device(candidate_dev);
    }

    ESP_LOGW(kTag, "BME680 not found on I2C address 0x76/0x77");
    return false;
}

bool SensorHub::ReadBme680Forced(float& temperature_c, float& humidity_pct, float& pressure_hpa, float& gas_kohm) {
    if (!bme_ready_ || bme_i2c_dev_ == nullptr) {
        return false;
    }

    bme68x_dev bme = {};
    bme.intf = BME68X_I2C_INTF;
    bme.intf_ptr = this;
    bme.read = BmeI2cRead;
    bme.write = BmeI2cWrite;
    bme.delay_us = BmeDelayUs;
    bme.amb_temp = 25;

    int8_t rslt = bme68x_init(&bme);
    if (rslt != BME68X_OK) {
        ESP_LOGW(kTag, "bme68x_init failed: %d", static_cast<int>(rslt));
        return false;
    }

    bme68x_conf conf = {};
    conf.filter = BME68X_FILTER_OFF;
    conf.odr = BME68X_ODR_NONE;
    conf.os_hum = BME68X_OS_2X;
    conf.os_pres = BME68X_OS_4X;
    conf.os_temp = BME68X_OS_8X;
    rslt = bme68x_set_conf(&conf, &bme);
    if (rslt != BME68X_OK) {
        ESP_LOGW(kTag, "bme68x_set_conf failed: %d", static_cast<int>(rslt));
        return false;
    }

    bme68x_heatr_conf heatr_conf = {};
    heatr_conf.enable = BME68X_ENABLE;
    heatr_conf.heatr_temp = kBmeHeaterTempC;
    heatr_conf.heatr_dur = kBmeHeaterDurMs;
    rslt = bme68x_set_heatr_conf(BME68X_FORCED_MODE, &heatr_conf, &bme);
    if (rslt != BME68X_OK) {
        ESP_LOGW(kTag, "bme68x_set_heatr_conf failed: %d", static_cast<int>(rslt));
        return false;
    }

    rslt = bme68x_set_op_mode(BME68X_FORCED_MODE, &bme);
    if (rslt != BME68X_OK) {
        ESP_LOGW(kTag, "bme68x_set_op_mode failed: %d", static_cast<int>(rslt));
        return false;
    }

    const uint32_t wait_us = bme68x_get_meas_dur(BME68X_FORCED_MODE, &conf, &bme) +
                             static_cast<uint32_t>(heatr_conf.heatr_dur) * 1000U;
    BmeDelayUs(wait_us, &bme);

    bme68x_data data = {};
    uint8_t n_fields = 0;
    rslt = bme68x_get_data(BME68X_FORCED_MODE, &data, &n_fields, &bme);
    if (rslt != BME68X_OK || n_fields == 0 || !(data.status & BME68X_NEW_DATA_MSK)) {
        return false;
    }

    temperature_c = std::round(data.temperature * 100.0f) / 100.0f;
    humidity_pct = std::round(data.humidity * 100.0f) / 100.0f;
    pressure_hpa = std::round((data.pressure / 100.0f) * 100.0f) / 100.0f;
    gas_kohm = std::round((data.gas_resistance / 1000.0f) * 100.0f) / 100.0f;
    return true;
}

int8_t SensorHub::BmeI2cRead(uint8_t reg_addr, uint8_t* reg_data, uint32_t len, void* intf_ptr) {
    auto* self = static_cast<SensorHub*>(intf_ptr);
    if (self == nullptr || self->bme_i2c_dev_ == nullptr || reg_data == nullptr) {
        return static_cast<int8_t>(-1);
    }
    esp_err_t ret = i2c_master_transmit_receive(self->bme_i2c_dev_, &reg_addr, 1, reg_data, len, kI2cTimeoutMs);
    return (ret == ESP_OK) ? BME68X_INTF_RET_SUCCESS : static_cast<int8_t>(-1);
}

int8_t SensorHub::BmeI2cWrite(uint8_t reg_addr, const uint8_t* reg_data, uint32_t len, void* intf_ptr) {
    auto* self = static_cast<SensorHub*>(intf_ptr);
    if (self == nullptr || self->bme_i2c_dev_ == nullptr || reg_data == nullptr) {
        return static_cast<int8_t>(-1);
    }

    std::vector<uint8_t> tx;
    tx.reserve(len + 1U);
    tx.push_back(reg_addr);
    tx.insert(tx.end(), reg_data, reg_data + len);

    esp_err_t ret = i2c_master_transmit(self->bme_i2c_dev_, tx.data(), tx.size(), kI2cTimeoutMs);
    return (ret == ESP_OK) ? BME68X_INTF_RET_SUCCESS : static_cast<int8_t>(-1);
}

void SensorHub::BmeDelayUs(uint32_t period, void* intf_ptr) {
    (void)intf_ptr;
    if (period >= 1000U) {
        vTaskDelay(pdMS_TO_TICKS((period + 999U) / 1000U));
    } else {
        esp_rom_delay_us(period);
    }
}

std::string SensorHub::ToLowerAscii(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::string SensorHub::RouteIntent(const std::string& text) const {
    const std::string lower = ToLowerAscii(text);

    if (ContainsAny(lower, {"refresh_replay", "refresh replay", "refresh and replay", "refresh then replay"})) {
        return "refresh_replay";
    }
    if (ContainsAny(lower, {"replay", "report", "speak data", "read data"})) {
        return "replay";
    }
    if (ContainsAny(lower, {"refresh", "update data", "refresh data"})) {
        return "refresh";
    }
    return "none";
}

void SensorHub::PollPirOnce() {
    if (PIR_GPIO == GPIO_NUM_NC) {
        return;
    }

    const int level = gpio_get_level(PIR_GPIO);
    if (level == 0) {
        pir_latched_ = false;
        return;
    }

    if (pir_latched_) {
        return;
    }
    pir_latched_ = true;

    const int64_t now_ms = esp_timer_get_time() / 1000;
    bool should_notify = false;
    std::string notify_text;
    bool should_env_alert = false;
    std::string env_alert_text;
    std::string env_report_text;
    time_t env_alert_ts = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ResetPirCounterIfNeeded();
        if (!ShouldAllowPirTrigger(now_ms)) {
            return;
        }

        RefreshLocked();
        should_env_alert = CollectEnvAlertLocked(now_ms, env_alert_text, env_report_text);
        env_alert_ts = last_refresh_ts_;
        if (!has_hcho_ && !has_bme680_) {
            notify_text = "PIR triggered, but sensor data is not ready yet.";
            should_notify = true;
        } else {
            pir_trigger_count_today_++;
            last_pir_trigger_ms_ = now_ms;
            notify_text = FormatPirNotification();
            should_notify = true;
        }
    }

    if (should_notify) {
        Application::GetInstance().Schedule([this, notify_text]() {
            if (display_ != nullptr) {
                display_->ShowNotification(notify_text.c_str(), 5000);
                display_->SetChatMessage("system", notify_text.c_str());
            }
        });
    }
    if (should_env_alert) {
        EmitEnvAlert(env_alert_text, env_report_text, env_alert_ts);
    }
}

bool SensorHub::ShouldAllowPirTrigger(int64_t now_ms) {
    if (pir_trigger_count_today_ >= PIR_MAX_TRIGGERS_PER_DAY) {
        return false;
    }
    if (last_pir_trigger_ms_ > 0 && (now_ms - last_pir_trigger_ms_) < PIR_MIN_INTERVAL_MS) {
        return false;
    }
    return true;
}

void SensorHub::ResetPirCounterIfNeeded() {
    const time_t now = time(nullptr);
    struct tm local_tm = {};
    localtime_r(&now, &local_tm);
    const int marker = (local_tm.tm_year + 1900) * 1000 + local_tm.tm_yday;
    if (marker != pir_day_marker_) {
        pir_day_marker_ = marker;
        pir_trigger_count_today_ = 0;
    }
}

std::string SensorHub::FormatLocalTime(time_t ts) const {
    time_t t = ts > 0 ? ts : time(nullptr);
    struct tm local_tm = {};
    localtime_r(&t, &local_tm);
    char buf[32];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &local_tm);
    return std::string(buf);
}

std::string SensorHub::BuildUtcIsoTime(time_t ts) const {
    time_t t = ts > 0 ? ts : time(nullptr);
    struct tm utc_tm = {};
    gmtime_r(&t, &utc_tm);
    char buf[32];
    strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &utc_tm);
    return std::string(buf);
}

std::string SensorHub::FormatPirNotification() {
    std::string text = "PIR triggered at ";
    text += FormatLocalTime(last_refresh_ts_);
    text += ". ";

    if (has_hcho_) {
        char hcho_buf[24];
        snprintf(hcho_buf, sizeof(hcho_buf), "%.2f", hcho_ppm_);
        text += "HCHO ";
        text += hcho_buf;
        text += " ppm. ";
    } else if (adc_ready_ && hcho_warmup_remaining_ms_ > 0) {
        const int remain_sec = static_cast<int>((hcho_warmup_remaining_ms_ + 999) / 1000);
        text += "HCHO warming up (";
        text += std::to_string(remain_sec);
        text += "s left). ";
    }

    if (has_bme680_) {
        char temp_buf[24];
        snprintf(temp_buf, sizeof(temp_buf), "%.2f", bme_temp_c_);
        text += "Temp ";
        text += temp_buf;
        text += " C. ";
    }

    text += "PIR count today ";
    text += std::to_string(pir_trigger_count_today_);
    text += ", daily limit ";
    text += std::to_string(PIR_MAX_TRIGGERS_PER_DAY);
    text += ".";
    return text;
}

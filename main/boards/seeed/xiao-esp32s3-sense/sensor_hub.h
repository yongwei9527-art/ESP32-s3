#ifndef XIAO_ESP32S3_SENSE_SENSOR_HUB_H
#define XIAO_ESP32S3_SENSE_SENSOR_HUB_H

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <cJSON.h>
#include <esp_adc/adc_oneshot.h>
#include <driver/i2c_master.h>

#include <cstdint>
#include <ctime>
#include <mutex>
#include <string>

class Board;
class Display;

class SensorHub {
public:
    SensorHub() = default;
    ~SensorHub() = default;

    void Initialize(Board* board, Display* display, i2c_master_bus_handle_t i2c_bus = nullptr);
    void RegisterMcpTools();

    bool Refresh();
    std::string BuildReportText();
    cJSON* BuildJson();

private:
    static void PirTaskEntry(void* arg);

    bool RefreshLocked();
    bool CollectEnvAlertLocked(int64_t now_ms, std::string& alert_text, std::string& report_text);
    std::string BuildReportTextLocked();
    std::string BuildEnvAlertTextLocked() const;
    std::string BuildPeriodicReportPayloadLocked() const;
    void EmitEnvAlert(const std::string& alert_text, const std::string& report_text, time_t alert_ts);
    void PushMobileAlert(const std::string& alert_text, const std::string& report_text, time_t alert_ts);
    void PushPeriodicReport(const std::string& payload_json);
    bool ReadHchoPpm(float& ppm,
                     int* adc_raw = nullptr,
                     float* adc_voltage = nullptr,
                     float* hcho_rs = nullptr,
                     float* hcho_rs_r0 = nullptr);
    bool IsHchoWarmupLocked(int64_t now_ms, int64_t* remaining_ms = nullptr) const;
    bool InitBme680(i2c_master_bus_handle_t i2c_bus);
    bool ReadBme680Forced(float& temperature_c, float& humidity_pct, float& pressure_hpa, float& gas_kohm);
    static int8_t BmeI2cRead(uint8_t reg_addr, uint8_t* reg_data, uint32_t len, void* intf_ptr);
    static int8_t BmeI2cWrite(uint8_t reg_addr, const uint8_t* reg_data, uint32_t len, void* intf_ptr);
    static void BmeDelayUs(uint32_t period, void* intf_ptr);
    static std::string ToLowerAscii(std::string text);
    std::string RouteIntent(const std::string& text) const;
    void PollPirOnce();
    bool ShouldAllowPirTrigger(int64_t now_ms);
    void ResetPirCounterIfNeeded();
    std::string FormatLocalTime(time_t ts) const;
    std::string BuildUtcIsoTime(time_t ts) const;
    std::string FormatPirNotification();

    std::mutex mutex_;
    Board* board_ = nullptr;
    Display* display_ = nullptr;
    TaskHandle_t pir_task_ = nullptr;

    bool boot_report_done_ = false;
    bool has_hcho_ = false;
    bool has_chip_temp_ = false;
    bool has_bme680_ = false;
    float hcho_ppm_ = 0.0f;
    float chip_temp_c_ = 0.0f;
    float bme_temp_c_ = 0.0f;
    float bme_humidity_pct_ = 0.0f;
    float bme_pressure_hpa_ = 0.0f;
    float bme_gas_kohm_ = 0.0f;
    time_t last_refresh_ts_ = 0;
    uint32_t refresh_count_ = 0;

    bool pir_latched_ = false;
    int pir_day_marker_ = -1;
    int pir_trigger_count_today_ = 0;
    int64_t last_pir_trigger_ms_ = 0;
    int64_t last_env_alert_ms_ = 0;
    int64_t last_periodic_report_ms_ = 0;
    int64_t last_hw_refresh_ms_ = 0;

    bool adc_ready_ = false;
    adc_oneshot_unit_handle_t adc_handle_ = nullptr;
    adc_channel_t adc_channel_ = ADC_CHANNEL_0;
    int64_t hcho_warmup_start_ms_ = 0;
    int64_t hcho_warmup_remaining_ms_ = 0;
    bool hcho_adc_sample_ok_ = false;
    int hcho_adc_raw_ = 0;
    float hcho_adc_voltage_ = 0.0f;
    float hcho_rs_ = 0.0f;
    float hcho_rs_r0_ = 0.0f;

    bool bme_ready_ = false;
    uint8_t bme_addr_ = 0;
    i2c_master_dev_handle_t bme_i2c_dev_ = nullptr;
};

#endif // XIAO_ESP32S3_SENSE_SENSOR_HUB_H

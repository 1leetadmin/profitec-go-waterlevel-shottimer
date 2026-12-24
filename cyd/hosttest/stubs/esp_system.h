#pragma once
enum esp_reset_reason_t { ESP_RST_POWERON = 1, ESP_RST_SW = 3 };
extern esp_reset_reason_t fakeReset;
inline esp_reset_reason_t esp_reset_reason() { return fakeReset; }

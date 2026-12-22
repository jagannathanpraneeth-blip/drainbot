#pragma once
typedef enum { ESP_RST_UNKNOWN, ESP_RST_POWERON, ESP_RST_BROWNOUT = 9 } esp_reset_reason_t;
esp_reset_reason_t esp_reset_reason(void);

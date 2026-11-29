#include <stdio.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "esp_log.h"

static const char *TAG = "FW_CORE";

void app_main(void)
{
    ESP_LOGI(TAG, "Booted successfully");

    uint32_t usb_rx_count = 0;

    while (1) {
        int64_t uptime_ms = esp_timer_get_time() / 1000;

        printf("uptime_ms=%" PRId64 ",usb_rx=%" PRIu32 "\n", uptime_ms, usb_rx_count);
        fflush(stdout);

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
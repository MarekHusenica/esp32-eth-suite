#include <stdio.h>

#include "esp_system.h"
#include "esp_err.h"
#include "esp_event.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "eth_raw.h"

void app_main(void)
{
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    ESP_ERROR_CHECK(eth_raw_init());

    eth_raw_stats_t stats = {0};

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        eth_raw_get_stats(&stats);

        int64_t uptime_ms = esp_timer_get_time() / 1000;
        printf("STAT,uptime_ms=%lld,link=%d,eth_rx=%lu,eth_bytes=%lu,last_len=%lu,"
               "last_type=0x%04x,canary=%lu,free_heap=%lu,min_heap=%lu\n",
               (long long)uptime_ms, stats.link_up ? 1 : 0, (unsigned long)stats.rx_frames,
               (unsigned long)stats.rx_bytes, (unsigned long)stats.last_len, stats.last_ethertype,
               (unsigned long)stats.last_canary_seq, (unsigned long)esp_get_free_heap_size(),
               (unsigned long)esp_get_minimum_free_heap_size());
    }
}
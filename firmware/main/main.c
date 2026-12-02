#include <stdio.h>

#include "esp_err.h"
#include "esp_event.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "eth_raw.h"

static void print_frame_log(const eth_raw_frame_log_t *f) {
    printf(
        "RX,idx=%lu,ts_us=%lld,len=%lu,type=0x%04x,crc32=0x%08lx,"
        "src=%02x:%02x:%02x:%02x:%02x:%02x,dst=%02x:%02x:%02x:%02x:%02x:%02x,payload=",
        (unsigned long)f->rx_idx,
        (long long)f->timestamp_us,
        (unsigned long)f->length,
        f->ethertype,
        (unsigned long)f->crc32,
        f->src_mac[0], f->src_mac[1], f->src_mac[2], f->src_mac[3], f->src_mac[4], f->src_mac[5],
        f->dst_mac[0], f->dst_mac[1], f->dst_mac[2], f->dst_mac[3], f->dst_mac[4], f->dst_mac[5]
    );
    for (uint8_t i = 0; i < f->preview_len; i++) {
        printf("%02x", f->preview[i]);
    }
    printf("\n");
}

void app_main(void)
{
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    ESP_ERROR_CHECK(eth_raw_init());

    eth_raw_stats_t stats = {0};
    eth_raw_frame_log_t frame_log = {0};
    int64_t last_stat_ms = esp_timer_get_time() / 1000;

    while (1) {
        if (eth_raw_pop_frame_log(&frame_log, 50)) {
            print_frame_log(&frame_log);
        }

        int64_t now_ms = esp_timer_get_time() / 1000;
        if (now_ms - last_stat_ms >= 1000) {
            last_stat_ms = now_ms;
            eth_raw_get_stats(&stats);

            printf(
                "STAT,uptime_ms=%lld,link=%d,eth_rx=%lu,eth_bytes=%lu,q_drops=%lu,last_len=%lu,last_type=0x%04x\n",
                (long long)now_ms,
                stats.link_up ? 1 : 0,
                (unsigned long)stats.rx_frames,
                (unsigned long)stats.rx_bytes,
                (unsigned long)stats.queue_drops,
                (unsigned long)stats.last_len,
                stats.last_ethertype
            );
        }
    }
}
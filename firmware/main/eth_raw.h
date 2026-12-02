#ifndef ETH_RAW_H
#define ETH_RAW_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#define ETH_RAW_PREVIEW_LEN 32

typedef struct {
    uint32_t rx_frames;
    uint32_t rx_bytes;
    uint32_t queue_drops;
    uint32_t last_len;
    uint16_t last_ethertype;
    bool link_up;
} eth_raw_stats_t;

typedef struct {
    uint32_t rx_idx;
    int64_t timestamp_us;
    uint32_t length;
    uint32_t crc32;
    uint16_t ethertype;
    uint8_t dst_mac[6];
    uint8_t src_mac[6];
    uint8_t preview_len;
    uint8_t preview[ETH_RAW_PREVIEW_LEN];
} eth_raw_frame_log_t;

esp_err_t eth_raw_init(void);
void eth_raw_get_stats(eth_raw_stats_t *out_stats);
bool eth_raw_pop_frame_log(eth_raw_frame_log_t *out_log, uint32_t timeout_ms);

#endif
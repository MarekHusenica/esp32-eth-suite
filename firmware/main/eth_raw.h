#ifndef ETH_RAW_H
#define ETH_RAW_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

typedef struct {
    uint32_t rx_frames;
    uint32_t rx_bytes;
    uint32_t last_len;
    uint16_t last_ethertype;
    uint32_t last_canary_seq;
    bool link_up;
} eth_raw_stats_t;

esp_err_t eth_raw_init(void);

void eth_raw_get_stats(eth_raw_stats_t *out_stats);

#endif
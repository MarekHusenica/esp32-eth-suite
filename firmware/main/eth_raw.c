#include "eth_raw.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#include "esp_check.h"
#include "esp_eth.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_rom_crc.h"

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#include "soc/emac_mac_struct.h"

#define ETH_MDC_GPIO 31
#define ETH_MDIO_GPIO 52
#define ETH_PHY_RST_GPIO 51
#define ETH_PHY_ADDR 1

#define RX_LOG_QUEUE_DEPTH 64

static const char *TAG = "eth_raw";

static atomic_uint_fast32_t s_rx_frames = 0;
static atomic_uint_fast32_t s_rx_bytes = 0;
static atomic_uint_fast32_t s_last_len = 0;
static atomic_uint_fast16_t s_last_ethertype = 0;
static atomic_bool s_link_up = false;

static QueueHandle_t s_rx_log_queue = NULL;
static atomic_uint_fast32_t s_queue_drops = 0;

static esp_err_t eth_raw_rx_cb(esp_eth_handle_t eth_handle, uint8_t *buffer, uint32_t length, void *priv)
{
    (void)eth_handle;
    (void)priv;

    uint32_t idx = atomic_fetch_add(&s_rx_frames, 1);
    atomic_fetch_add(&s_rx_bytes, length);
    atomic_store(&s_last_len, length);

    eth_raw_frame_log_t rec = {0};
    rec.rx_idx = idx;
    rec.timestamp_us = esp_timer_get_time();
    rec.length = length;
    rec.crc32 = esp_rom_crc32_le(0, buffer, length);

    if (length >= 14) {
        memcpy(rec.dst_mac, buffer, 6);
        memcpy(rec.src_mac, buffer + 6, 6);
        rec.ethertype = (uint16_t)((buffer[12] << 8) | buffer[13]);
        atomic_store(&s_last_ethertype, rec.ethertype);

        uint32_t payload_len = length - 14;
        rec.preview_len = (payload_len < ETH_RAW_PREVIEW_LEN) ? (uint8_t)payload_len : ETH_RAW_PREVIEW_LEN;
        memcpy(rec.preview, buffer + 14, rec.preview_len);
    }

    if (s_rx_log_queue != NULL) {
        if (xQueueSend(s_rx_log_queue, &rec, 0) != pdTRUE) {
            atomic_fetch_add(&s_queue_drops, 1);
        }
    }

    free(buffer);
    return ESP_OK;
}

static void eth_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    (void)arg;
    (void)event_base;
    (void)event_data;

    switch (event_id) {
    case ETHERNET_EVENT_CONNECTED:
        atomic_store(&s_link_up, true);
        ESP_LOGI(TAG, "Ethernet link up");
        break;
    case ETHERNET_EVENT_DISCONNECTED:
        atomic_store(&s_link_up, false);
        ESP_LOGW(TAG, "Ethernet link down");
        break;
    case ETHERNET_EVENT_START:
        ESP_LOGI(TAG, "Ethernet started");
        break;
    case ETHERNET_EVENT_STOP:
        ESP_LOGI(TAG, "Ethernet Stopped");
        break;
    default:
        break;
    }
}

static void eth_raw_dump_emac_regs(void) {
    uint32_t gmac_cfg = EMAC_MAC.gmacconfig.val;
    uint32_t gmac_ff = EMAC_MAC.gmacff.val;

    bool ipc_en = (gmac_cfg >> 10) & 1U;
    bool je_en = (gmac_cfg >> 20) & 1U;

    ESP_LOGI(TAG, "EMAC gmacconfig=0x%08lx (IPC=%d, JE=%d) gmacff=0x%08lx",
             (unsigned long)gmac_cfg, ipc_en, je_en, (unsigned long)gmac_ff);
}

esp_err_t eth_raw_init(void)
{
    eth_mac_config_t mac_config = ETH_MAC_DEFAULT_CONFIG();
    eth_esp32_emac_config_t esp32_emac_config = ETH_ESP32_EMAC_DEFAULT_CONFIG();
    esp32_emac_config.smi_gpio.mdc_num = ETH_MDC_GPIO;
    esp32_emac_config.smi_gpio.mdio_num = ETH_MDIO_GPIO;

    esp_eth_mac_t *mac = esp_eth_mac_new_esp32(&esp32_emac_config, &mac_config);
    ESP_RETURN_ON_FALSE(mac != NULL, ESP_FAIL, TAG, "Failed to create EMAC");

    eth_phy_config_t phy_config = ETH_PHY_DEFAULT_CONFIG();
    phy_config.phy_addr = ETH_PHY_ADDR;
    phy_config.reset_gpio_num = ETH_PHY_RST_GPIO;

    esp_eth_phy_t *phy = esp_eth_phy_new_generic(&phy_config);
    ESP_RETURN_ON_FALSE(phy != NULL, ESP_FAIL, TAG, "Failed to create PHY");

    esp_eth_config_t config = ETH_DEFAULT_CONFIG(mac, phy);
    esp_eth_handle_t eth_handle = NULL;
    ESP_RETURN_ON_ERROR(esp_eth_driver_install(&config, &eth_handle), TAG, "Driver install failed");

    ESP_RETURN_ON_ERROR(esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, &eth_event_handler, NULL), TAG,
                        "Event handler register failed");

    ESP_RETURN_ON_ERROR(esp_eth_update_input_path(eth_handle, eth_raw_rx_cb, NULL), TAG,
                        "Failed to set raw RX callback");

    bool promiscuous = true;
    ESP_RETURN_ON_ERROR(esp_eth_ioctl(eth_handle, ETH_CMD_S_PROMISCUOUS, &promiscuous), TAG,
                        "Failed to enable promiscuous mode");

    s_rx_log_queue = xQueueCreate(RX_LOG_QUEUE_DEPTH, sizeof(eth_raw_frame_log_t));
    ESP_RETURN_ON_FALSE(s_rx_log_queue != NULL, ESP_ERR_NO_MEM, TAG, "Failed to create RX log queue");

    ESP_RETURN_ON_ERROR(esp_eth_start(eth_handle), TAG, "Failed to start Ethernet");
    ESP_LOGI(TAG, "Ethernet initialized");

    EMAC_MAC.gmacconfig.val &= ~(1U << 10);

    eth_raw_dump_emac_regs();
    return ESP_OK;
}

void eth_raw_get_stats(eth_raw_stats_t *out_stats)
{
    if (out_stats == NULL) {
        return;
    }
    out_stats->rx_frames = (uint32_t)atomic_load(&s_rx_frames);
    out_stats->rx_bytes = (uint32_t)atomic_load(&s_rx_bytes);
    out_stats->queue_drops = (uint32_t)atomic_load(&s_queue_drops);
    out_stats->last_len = (uint32_t)atomic_load(&s_last_len);
    out_stats->last_ethertype = (uint16_t)atomic_load(&s_last_ethertype);
    out_stats->link_up = atomic_load(&s_link_up);
}

bool eth_raw_pop_frame_log(eth_raw_frame_log_t *out_log, uint32_t timeout_ms) {
    if (s_rx_log_queue == NULL || out_log == NULL) {
        return false;
    }
    return xQueueReceive(s_rx_log_queue, out_log, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}

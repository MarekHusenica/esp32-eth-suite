#include "eth_raw.h"

#include <stdatomic.h>
#include <stdlib.h>

#include "esp_check.h"
#include "esp_eth.h"
#include "esp_event.h"
#include "esp_log.h"

#define ETH_MDC_GPIO 31
#define ETH_MDIO_GPIO 52
#define ETH_PHY_RST_GPIO 51
#define ETH_PHY_ADDR 1

static const char *TAG = "eth_raw";

static atomic_uint_fast32_t s_rx_frames = 0;
static atomic_uint_fast32_t s_rx_bytes = 0;
static atomic_uint_fast32_t s_last_len = 0;
static atomic_uint_fast16_t s_last_ethertype = 0;
static atomic_uint_fast32_t s_last_canary_seq = 0;
static atomic_bool s_link_up = false;

static esp_err_t eth_raw_rx_cb(esp_eth_handle_t eth_handle, uint8_t *buffer, uint32_t length, void *priv)
{
    (void)eth_handle;
    (void)priv;

    atomic_fetch_add(&s_rx_frames, 1);
    atomic_fetch_add(&s_rx_bytes, length);
    atomic_store(&s_last_len, length);

    uint16_t ethertype = 0;
    if (length >= 14) {
        ethertype = (uint16_t)((buffer[12] << 8) | buffer[13]);
        atomic_store(&s_last_ethertype, ethertype);
    }

    if (ethertype == 0x88B5 && length >= 18) {
        uint32_t seq = ((uint32_t)buffer[14] << 24) | ((uint32_t)buffer[15] << 16) | ((uint32_t)buffer[16] << 8) |
                       ((uint32_t)buffer[17]);
        atomic_store(&s_last_canary_seq, seq);
    }

    ESP_LOGD(TAG, "RX frame: len=%lu ethertype=0x%04x", (unsigned long)length, ethertype);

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

    ESP_RETURN_ON_ERROR(esp_eth_start(eth_handle), TAG, "Failed to start Ethernet");
    ESP_LOGI(TAG, "Ethernet initialized");
    return ESP_OK;
}

void eth_raw_get_stats(eth_raw_stats_t *out_stats)
{
    if (out_stats == NULL) {
        return;
    }
    out_stats->rx_frames = (uint32_t)atomic_load(&s_rx_frames);
    out_stats->rx_bytes = (uint32_t)atomic_load(&s_rx_bytes);
    out_stats->last_len = (uint32_t)atomic_load(&s_last_len);
    out_stats->last_ethertype = (uint16_t)atomic_load(&s_last_ethertype);
    out_stats->last_canary_seq = (uint32_t)atomic_load(&s_last_canary_seq);
    out_stats->link_up = atomic_load(&s_link_up);
}

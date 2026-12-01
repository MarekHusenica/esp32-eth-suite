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

void eth_event_handler(void);
void eth_raw_rx_cb(void);

esp_err_t eth_raw_init(void) {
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

    ESP_RETURN_ON_ERROR(
        esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, &eth_event_handler, NULL),
        TAG,
        "Event handler register failed"
    );

    ESP_RETURN_ON_ERROR(
        esp_eth_update_input_path(eth_handle, eth_raw_rx_cb, NULL),
        TAG,
        "Failed to set raw RX callback"
    );

    ESP_RETURN_ON_ERROR(esp_eth_start(eth_handle), TAG, "Failed to start Ethernet");
    ESP_LOGI(TAG, "Ethernet initialized");
    return ESP_OK;
}

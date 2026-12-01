#include "panel_wifi.h"

#include <stdbool.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "esp_check.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

typedef enum {
    WIFI_OFF,
    WIFI_SETUP,
    WIFI_JOINING,
    WIFI_RETRY,
    WIFI_ONLINE,
} link_state_t;

typedef struct {
    link_state_t state;
    esp_ip4_addr_t address;
    int64_t retry_at;
} link_status_t;

static const char *TAG = "panel_wifi";
static portMUX_TYPE link_lock = portMUX_INITIALIZER_UNLOCKED;
static link_status_t link;
static atomic_bool has_network;
static StaticSemaphore_t station_guard_storage;
static SemaphoreHandle_t station_guard;

static link_status_t read_link(void)
{
    portENTER_CRITICAL(&link_lock);
    link_status_t status = link;
    portEXIT_CRITICAL(&link_lock);
    return status;
}

static void set_link(link_state_t state, esp_ip4_addr_t address, int64_t retry_at)
{
    portENTER_CRITICAL(&link_lock);
    link = (link_status_t){state, address, retry_at};
    portEXIT_CRITICAL(&link_lock);
}

static void wifi_event(void *context, esp_event_base_t base, int32_t id, void *event)
{
    (void)context;
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP && atomic_load(&has_network)) {
        const ip_event_got_ip_t *ip = event;
        set_link(WIFI_ONLINE, ip->ip_info.ip, 0);
        ESP_LOGI(TAG, "Connected. IPv4 " IPSTR, IP2STR(&ip->ip_info.ip));
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        set_link(atomic_load(&has_network) ? WIFI_RETRY : WIFI_SETUP, (esp_ip4_addr_t){0}, 0);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED && atomic_load(&has_network)) {
        set_link(WIFI_RETRY, (esp_ip4_addr_t){0}, esp_timer_get_time() + 5000000);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_STOP) {
        set_link(WIFI_OFF, (esp_ip4_addr_t){0}, 0);
    }
}

esp_err_t panel_wifi_init(void)
{
    station_guard = xSemaphoreCreateMutexStatic(&station_guard_storage);
    ESP_RETURN_ON_ERROR(esp_netif_init(), TAG, "start network interfaces");
    ESP_RETURN_ON_ERROR(esp_event_loop_create_default(), TAG, "start event loop");
    ESP_RETURN_ON_FALSE(esp_netif_create_default_wifi_sta(), ESP_ERR_NO_MEM, TAG, "create Wi-Fi station");

    const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_RETURN_ON_ERROR(esp_wifi_init(&init), TAG, "initialize Wi-Fi driver");
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), TAG, "select station mode");
    ESP_RETURN_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_FLASH), TAG, "enable saved network");

    wifi_config_t saved = {0};
    ESP_RETURN_ON_ERROR(esp_wifi_get_config(WIFI_IF_STA, &saved), TAG, "load saved network");
    atomic_store(&has_network, saved.sta.ssid[0] != 0);
    explicit_bzero(&saved, sizeof(saved));

    ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, NULL),
                        TAG, "register Wi-Fi events");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, NULL),
                        TAG, "register IP event");
    ESP_RETURN_ON_ERROR(esp_wifi_start(), TAG, "start Wi-Fi station");
    ESP_LOGI(TAG, "Wi-Fi station ready. Saved network: %s", atomic_load(&has_network) ? "yes" : "no");
    return ESP_OK;
}

void panel_wifi_poll(void)
{
    if (!station_guard || xSemaphoreTake(station_guard, 0) != pdTRUE) {
        return;
    }
    const link_status_t status = read_link();
    if (status.state == WIFI_RETRY && esp_timer_get_time() >= status.retry_at) {
        set_link(WIFI_JOINING, (esp_ip4_addr_t){0}, 0);
        esp_err_t err = esp_wifi_connect();
        if (err != ESP_OK) {
            set_link(WIFI_RETRY, (esp_ip4_addr_t){0}, esp_timer_get_time() + 5000000);
            ESP_LOGW(TAG, "Connect request failed: %s", esp_err_to_name(err));
        }
    }
    xSemaphoreGive(station_guard);
}

bool panel_wifi_is_connected(void)
{
    return read_link().state == WIFI_ONLINE;
}

void panel_wifi_status_text(char *text, size_t size)
{
    const link_status_t status = read_link();
    switch (status.state) {
    case WIFI_ONLINE:
        snprintf(text, size, "IP " IPSTR, IP2STR(&status.address));
        break;
    case WIFI_JOINING:
        snprintf(text, size, "WIFI JOINING");
        break;
    case WIFI_RETRY:
        snprintf(text, size, "WIFI RETRY");
        break;
    case WIFI_SETUP:
        snprintf(text, size, "WIFI SETUP");
        break;
    default:
        snprintf(text, size, "WIFI OFF");
        break;
    }
}

esp_err_t panel_wifi_scan(uint16_t *count)
{
    if (!station_guard || read_link().state == WIFI_OFF) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(station_guard, portMAX_DELAY);
    esp_err_t err = esp_wifi_scan_start(NULL, true);
    if (err == ESP_OK) {
        err = esp_wifi_scan_get_ap_num(count);
        esp_wifi_clear_ap_list();
    }
    xSemaphoreGive(station_guard);
    return err;
}

esp_err_t panel_wifi_save_network(const char *ssid, const char *password)
{
    if (!station_guard || read_link().state == WIFI_OFF) {
        return ESP_ERR_INVALID_STATE;
    }
    wifi_config_t config = {0};
    size_t ssid_size = strlen(ssid);
    size_t password_size = strlen(password);
    ESP_RETURN_ON_FALSE(ssid_size && ssid_size <= sizeof(config.sta.ssid), ESP_ERR_INVALID_ARG,
                        TAG, "SSID must contain 1 to 32 bytes");
    bool hex_key = password_size == 64 && strspn(password, "0123456789abcdefABCDEF") == 64;
    ESP_RETURN_ON_FALSE(!password_size || (password_size >= 8 && password_size <= 63) || hex_key,
                        ESP_ERR_INVALID_ARG, TAG, "use an empty password, 8 to 63 characters, or a 64-digit hex key");

    memcpy(config.sta.ssid, ssid, ssid_size);
    memcpy(config.sta.password, password, password_size);
    config.sta.threshold.authmode = password_size ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;

    xSemaphoreTake(station_guard, portMAX_DELAY);
    esp_err_t err = esp_wifi_stop();
    if (err == ESP_OK) {
        err = esp_wifi_set_config(WIFI_IF_STA, &config);
        if (err != ESP_OK) {
            esp_wifi_start();
        }
    }
    explicit_bzero(&config, sizeof(config));
    xSemaphoreGive(station_guard);
    return err;
}

esp_err_t panel_wifi_forget_network(void)
{
    if (!station_guard) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(station_guard, portMAX_DELAY);
    esp_err_t err = esp_wifi_stop();
    if (err == ESP_OK) {
        const wifi_config_t empty = {0};
        err = esp_wifi_set_config(WIFI_IF_STA, (wifi_config_t *)&empty);
        if (err == ESP_OK) {
            atomic_store(&has_network, false);
            set_link(WIFI_SETUP, (esp_ip4_addr_t){0}, 0);
        }
        esp_err_t started = esp_wifi_start();
        if (err == ESP_OK) {
            err = started;
        }
    }
    xSemaphoreGive(station_guard);
    return err;
}

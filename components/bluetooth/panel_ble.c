#include "panel_ble.h"

#include <stdatomic.h>
#include <string.h>

#include "esp_log.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "host/ble_hs.h"
#include "host/ble_sm.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "os/os_mbuf.h"
#include "panel_wifi.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

typedef enum { BLE_OFF, BLE_READY, BLE_CONNECTED } ble_state_t;

enum {
    COMMAND_QUEUE_SIZE = 4,
    COMMAND_PACKET_SIZE = 20,
    SELECT_OLED_PART = 6,
    OLED_PART_BYTES = 256,
    OLED_PART_COUNT = PANEL_BLE_OLED_BYTES / OLED_PART_BYTES,
    REPORT_BYTES = 416,
    REVISION_BYTES = 4,
    SECURE_READ = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_READ_AUTHEN,
    SECURE_WRITE = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC | BLE_GATT_CHR_F_WRITE_AUTHEN,
};

static const char *TAG = "panel_ble";
static const char device_name[] = "ESP32-Panel";
static atomic_int state;
static atomic_int pairing_code = -1;
static uint8_t address_type;
static QueueHandle_t commands;
static StaticQueue_t command_queue;
static uint8_t command_storage[COMMAND_QUEUE_SIZE * sizeof(panel_ble_command_t)];

static portMUX_TYPE view_lock = portMUX_INITIALIZER_UNLOCKED;
static uint8_t latest_frame[PANEL_BLE_FRAME_BYTES];
static size_t latest_frame_length;
static char latest_report[REPORT_BYTES];
static size_t report_length;
static uint32_t report_revision;
static uint8_t latest_oled[PANEL_BLE_OLED_BYTES];
static uint32_t oled_revision;

// NimBLE invokes these ATT handlers serially for the single peripheral link.
static uint8_t oled_part;
static uint8_t oled_read_pixels[PANEL_BLE_OLED_BYTES];
static uint32_t oled_read_revision;

#define PANEL_UUID(id) BLE_UUID128_INIT(0x82, 0xca, 0x3c, 0xdf, 0xe9, 0x69, 0x2e, 0xa1, \
                                       0x0b, 0x4f, 0x67, 0x3e, id, 0x27, 0x96, 0x7a)

static const ble_uuid128_t service_uuid = PANEL_UUID(0x10);
static const ble_uuid128_t status_uuid = PANEL_UUID(0x11);
static const ble_uuid128_t control_uuid = PANEL_UUID(0x12);
static const ble_uuid128_t screen_uuid = PANEL_UUID(0x13);
static const ble_uuid128_t report_uuid = PANEL_UUID(0x14);
static const ble_uuid128_t oled_uuid = PANEL_UUID(0x15);

void ble_store_config_init(void);

static int status_access(uint16_t connection, uint16_t attribute, struct ble_gatt_access_ctxt *context, void *arg)
{
    (void)connection;
    (void)attribute;
    (void)arg;
    char text[24];
    panel_wifi_status_text(text, sizeof(text));
    return os_mbuf_append(context->om, text, strlen(text)) ? BLE_ATT_ERR_INSUFFICIENT_RES : 0;
}

static int control_access(uint16_t connection, uint16_t attribute, struct ble_gatt_access_ctxt *context, void *arg)
{
    (void)connection;
    (void)attribute;
    (void)arg;
    uint16_t length = OS_MBUF_PKTLEN(context->om);
    uint8_t packet[COMMAND_PACKET_SIZE];
    if (context->offset || !length || length > sizeof(packet) ||
        os_mbuf_copydata(context->om, 0, length, packet) != 0) {
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }

    if (packet[0] == SELECT_OLED_PART && length == 2 && packet[1] < OLED_PART_COUNT) {
        oled_part = packet[1];
        return 0;
    }
    panel_ble_command_t command = {.action = packet[0]};
    switch (command.action) {
    case PANEL_BLE_FACE:
    case PANEL_BLE_KEY:
        if (length != 2) {
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
        command.value = packet[1];
        break;
    case PANEL_BLE_FORGET_WIFI:
    case PANEL_BLE_STATUS:
        if (length != 1) {
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
        break;
    default:
        return BLE_ATT_ERR_REQ_NOT_SUPPORTED;
    }
    return xQueueSend(commands, &command, 0) == pdTRUE ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

static void write_revision(uint8_t *packet, uint32_t revision)
{
    for (int i = 0; i < REVISION_BYTES; ++i) {
        packet[i] = (uint8_t)(revision >> (8 * i));
    }
}

static int screen_access(uint16_t connection, uint16_t attribute, struct ble_gatt_access_ctxt *context, void *arg)
{
    (void)connection;
    (void)attribute;
    (void)arg;
    static uint8_t packet[PANEL_BLE_FRAME_BYTES];
    static size_t length;
    // A Read Blob must see the same frame as the preceding Read request.
    if (context->offset == 0) {
        portENTER_CRITICAL(&view_lock);
        length = latest_frame_length;
        memcpy(packet, latest_frame, length);
        portEXIT_CRITICAL(&view_lock);
    }
    return os_mbuf_append(context->om, packet, length) ? BLE_ATT_ERR_INSUFFICIENT_RES : 0;
}

static int report_access(uint16_t connection, uint16_t attribute, struct ble_gatt_access_ctxt *context, void *arg)
{
    (void)connection;
    (void)attribute;
    (void)arg;
    static uint8_t packet[REVISION_BYTES + REPORT_BYTES];
    static size_t length;
    if (context->offset == 0) {
        portENTER_CRITICAL(&view_lock);
        write_revision(packet, report_revision);
        memcpy(packet + REVISION_BYTES, latest_report, report_length);
        length = REVISION_BYTES + report_length;
        portEXIT_CRITICAL(&view_lock);
    }
    return os_mbuf_append(context->om, packet, length) ? BLE_ATT_ERR_INSUFFICIENT_RES : 0;
}

static int oled_access(uint16_t connection, uint16_t attribute, struct ble_gatt_access_ctxt *context, void *arg)
{
    (void)connection;
    (void)attribute;
    (void)arg;
    if (context->offset == 0 && oled_part == 0) {
        portENTER_CRITICAL(&view_lock);
        oled_read_revision = oled_revision;
        memcpy(oled_read_pixels, latest_oled, sizeof(oled_read_pixels));
        portEXIT_CRITICAL(&view_lock);
    }
    uint8_t packet[REVISION_BYTES + OLED_PART_BYTES];
    write_revision(packet, oled_read_revision);
    if (oled_read_revision) {
        memcpy(packet + REVISION_BYTES, oled_read_pixels + oled_part * OLED_PART_BYTES, OLED_PART_BYTES);
    }
    size_t length = REVISION_BYTES + (oled_read_revision ? OLED_PART_BYTES : 0);
    return os_mbuf_append(context->om, packet, length) ? BLE_ATT_ERR_INSUFFICIENT_RES : 0;
}

static const struct ble_gatt_chr_def characteristics[] = {
    {
        .uuid = &status_uuid.u,
        .access_cb = status_access,
        .flags = BLE_GATT_CHR_F_READ,
    },
    {.uuid = &control_uuid.u, .access_cb = control_access, .flags = SECURE_WRITE, .min_key_size = 16},
    {.uuid = &screen_uuid.u, .access_cb = screen_access, .flags = SECURE_READ, .min_key_size = 16},
    {.uuid = &report_uuid.u, .access_cb = report_access, .flags = SECURE_READ, .min_key_size = 16},
    {.uuid = &oled_uuid.u, .access_cb = oled_access, .flags = SECURE_READ, .min_key_size = 16},
    {0},
};

static const struct ble_gatt_svc_def services[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &service_uuid.u,
        .characteristics = characteristics,
    },
    {0},
};

static int gap_event(struct ble_gap_event *event, void *arg);

static void advertise(void)
{
    const struct ble_hs_adv_fields fields = {
        .flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP,
        .name = (const uint8_t *)device_name,
        .name_len = sizeof(device_name) - 1,
        .name_is_complete = 1,
    };
    const struct ble_hs_adv_fields response = {
        .uuids128 = &service_uuid,
        .num_uuids128 = 1,
        .uuids128_is_complete = 1,
    };
    const struct ble_gap_adv_params params = {
        .conn_mode = BLE_GAP_CONN_MODE_UND,
        .disc_mode = BLE_GAP_DISC_MODE_GEN,
    };

    int rc = ble_gap_adv_set_fields(&fields);
    if (rc == 0) {
        rc = ble_gap_adv_rsp_set_fields(&response);
    }
    if (rc == 0) {
        rc = ble_gap_adv_start(address_type, NULL, BLE_HS_FOREVER, &params, gap_event, NULL);
    }
    if (rc != 0) {
        atomic_store(&state, BLE_OFF);
        ESP_LOGE(TAG, "Advertising failed: %d", rc);
        return;
    }
    atomic_store(&state, BLE_READY);
    ESP_LOGI(TAG, "Advertising as %s", device_name);
}

static int gap_event(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            portENTER_CRITICAL(&view_lock);
            report_length = 0;
            portEXIT_CRITICAL(&view_lock);
            oled_part = 0;
            oled_read_revision = 0;
            atomic_store(&state, BLE_CONNECTED);
            ESP_LOGI(TAG, "BLE client connected");
        } else {
            advertise();
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        atomic_store(&pairing_code, -1);
        xQueueReset(commands);
        advertise();
        break;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        advertise();
        break;
    case BLE_GAP_EVENT_ENC_CHANGE:
        atomic_store(&pairing_code, -1);
        break;
    case BLE_GAP_EVENT_PASSKEY_ACTION:
        if (event->passkey.params.action == BLE_SM_IOACT_DISP) {
            struct ble_sm_io io = {.action = BLE_SM_IOACT_DISP, .passkey = esp_random() % 1000000U};
            int rc = ble_sm_inject_io(event->passkey.conn_handle, &io);
            if (rc == 0) {
                atomic_store(&pairing_code, (int)io.passkey);
            }
            return rc;
        }
        break;
    default:
        break;
    }
    return 0;
}

static void on_sync(void)
{
    int rc = ble_hs_id_infer_auto(0, &address_type);
    if (rc == 0) {
        advertise();
    } else {
        ESP_LOGE(TAG, "Could not select BLE address: %d", rc);
    }
}

static void on_reset(int reason)
{
    atomic_store(&state, BLE_OFF);
    atomic_store(&pairing_code, -1);
    xQueueReset(commands);
    ESP_LOGW(TAG, "BLE host reset: %d", reason);
}

static void host_task(void *arg)
{
    (void)arg;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

esp_err_t panel_ble_init(void)
{
    commands = xQueueCreateStatic(COMMAND_QUEUE_SIZE, sizeof(panel_ble_command_t), command_storage, &command_queue);
    esp_err_t err = nimble_port_init();
    if (err != ESP_OK) {
        return err;
    }
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;
    ble_hs_cfg.sm_io_cap = BLE_HS_IO_DISPLAY_ONLY;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 1;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist |= BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist |= BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_store_config_init();
    ble_svc_gap_init();
    ble_svc_gatt_init();

    int rc = ble_svc_gap_device_name_set(device_name);
    if (rc == 0) {
        rc = ble_gatts_count_cfg(services);
    }
    if (rc == 0) {
        rc = ble_gatts_add_svcs(services);
    }
    if (rc != 0) {
        ESP_LOGE(TAG, "GATT setup failed: %d", rc);
        nimble_port_deinit();
        return ESP_FAIL;
    }
    nimble_port_freertos_init(host_task);
    return ESP_OK;
}

const char *panel_ble_status_text(void)
{
    switch (atomic_load(&state)) {
    case BLE_READY:
        return "BLE READY";
    case BLE_CONNECTED:
        return "BLE CONNECTED";
    default:
        return "BLE OFF";
    }
}

bool panel_ble_connected(void)
{
    return atomic_load(&state) == BLE_CONNECTED;
}

int panel_ble_pairing_code(void)
{
    return atomic_load(&pairing_code);
}

bool panel_ble_read_command(panel_ble_command_t *command)
{
    return commands && xQueueReceive(commands, command, 0) == pdTRUE;
}

void panel_ble_publish_frame(const uint8_t *bytes, size_t length)
{
    if (length > sizeof(latest_frame)) {
        return;
    }
    portENTER_CRITICAL(&view_lock);
    memcpy(latest_frame, bytes, length);
    latest_frame_length = length;
    portEXIT_CRITICAL(&view_lock);
}

void panel_ble_publish_oled(const uint8_t pixels[PANEL_BLE_OLED_BYTES], uint32_t revision)
{
    portENTER_CRITICAL(&view_lock);
    if (oled_revision != revision) {
        if (revision && pixels) {
            memcpy(latest_oled, pixels, sizeof(latest_oled));
        }
        oled_revision = revision;
    }
    portEXIT_CRITICAL(&view_lock);
}

void panel_ble_report(const char *message)
{
    if (!panel_ble_connected()) {
        return;
    }
    size_t length = strnlen(message, sizeof(latest_report));
    portENTER_CRITICAL(&view_lock);
    ++report_revision;
    memcpy(latest_report, message, length);
    report_length = length;
    portEXIT_CRITICAL(&view_lock);
}

// BLE test. Advertises as "ECExo" so the laptop can find and connect to it and sends a counter to the laptop as a notification
// Sources: Adapted from ESP-IDF example bluetooth/nimble/bleprph (Apache-2.0). I kept only the init sequence, advertising and connect/disconnect handling.

#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "blelink.h"

static const ble_uuid128_t ECEXO_SVC_UUID = BLE_UUID128_INIT(0xff, 0x1f, 0xa5, 0x9b, 0xfb, 0x8c, 0xa1, 0x9b, 0x17, 0x46, 0xa5, 0x8e, 0xf0, 0x58, 0x76, 0x9b);
static const ble_uuid128_t TELEM_CHR_UUID = BLE_UUID128_INIT(0x16, 0x80, 0x61, 0x8f, 0x0f, 0xd5, 0x98, 0xad, 0x49, 0x41, 0x97, 0xc4, 0x76, 0xca, 0x18, 0xc8);

static uint16_t telem_val_handle;
static uint8_t own_addr_type;
static volatile uint16_t conn_handle = BLE_HS_CONN_HANDLE_NONE;
static volatile bool notify_enabled = false;

static int telemAccess(uint16_t conn_handle, uint16_t attr_handle, struct ble_gatt_access_ctxt *ctxt, void *arg);
static void onSync(void);
static void hostTask(void *param);
static int gapEvent(struct ble_gap_event *event, void *arg);
static void bleAdvertise(void);
void bleLinkInit(void);
static void notifyCounter(void *arg);

static int telemAccess(uint16_t conn_handle, uint16_t attr_handle, struct ble_gatt_access_ctxt *ctxt, void *arg) {
    return 0;
}

static const struct ble_gatt_svc_def gatt_svcs[] = {{
    .type = BLE_GATT_SVC_TYPE_PRIMARY,
    .uuid = &ECEXO_SVC_UUID.u,
    .characteristics = (struct ble_gatt_chr_def[]) {{
        .uuid = &TELEM_CHR_UUID.u,
        .access_cb = telemAccess,
        .flags = BLE_GATT_CHR_F_NOTIFY,
        .val_handle = &telem_val_handle,
    },
    { 0 }, // end of characteristics
    },
},
{ 0 }, // end of services
};

static void onSync(void) {
    int rc = ble_hs_id_infer_auto(0, &own_addr_type);
    if (rc != 0) {
        printf("sync failed: %d\n", rc);
        return;
    }
    bleAdvertise();
}

static void hostTask(void *param) {
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static int gapEvent(struct ble_gap_event *event, void *arg) {
    switch(event->type) {
        case BLE_GAP_EVENT_CONNECT:
            if(event->connect.status == 0) {
                conn_handle = event->connect.conn_handle;
                printf("Connection SUccesful\n");
            } else {
                printf("Connection failed: %d\n", event->connect.status);
                bleAdvertise();
            }    
            break;
        case BLE_GAP_EVENT_DISCONNECT: 
            printf("Disconnected because: %d\n", event->disconnect.reason); 
            conn_handle = BLE_HS_CONN_HANDLE_NONE;
            notify_enabled = false;
            bleAdvertise(); 
            break;
        case BLE_GAP_EVENT_SUBSCRIBE: 
            if (event->subscribe.attr_handle == telem_val_handle){
                notify_enabled = event->subscribe.cur_notify;
                printf("Notify Subscribed: %d\n", notify_enabled);
            }
            break;
        case BLE_GAP_EVENT_MTU: 
            printf("MTU: %d\n", event->mtu.value);
        case BLE_GAP_EVENT_ADV_COMPLETE:
            bleAdvertise();
            break;
        default: 
            break;
    }
    return 0;
}

static void bleAdvertise(void) {
    struct ble_hs_adv_fields fields;
    memset(&fields, 0, sizeof(fields));
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    const char *name = ble_svc_gap_device_name();
    fields.name = (uint8_t *)name;
    fields.name_len = strlen(name);
    fields.name_is_complete = 1;

    fields.uuids128 = &ECEXO_SVC_UUID;
    fields.num_uuids128 = 1;
    fields.uuids128_is_complete = 1;

    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        printf("advertisement fields setting failed: %d\n", rc);
        return;
    }

    struct ble_gap_adv_params adv_params;
    memset(&adv_params, 0, sizeof(adv_params));
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;

    rc = ble_gap_adv_start(own_addr_type, NULL, BLE_HS_FOREVER, &adv_params, gapEvent, NULL);

    if(rc != 0) {
        printf("adv_start failed: %d\n", rc);
        return;
    }
}

static void notifyCounter(void *arg) {
    uint8_t counter = 0;

    while (1) {
        if (conn_handle != BLE_HS_CONN_HANDLE_NONE && notify_enabled) {
            struct os_mbuf *om = ble_hs_mbuf_from_flat(&counter, sizeof(counter));

            if (om != NULL) {
                int rc = ble_gatts_notify_custom(conn_handle, telem_val_handle, om);
                if (rc == 0) {
                    counter++;
                } else {
                    printf("notify failed: %d\n", rc);
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void bleLinkInit(void) {
    if (nimble_port_init() != ESP_OK) {
        printf("Port init failed\n");
        return;
    }

    ble_hs_cfg.sync_cb = onSync;
    ble_svc_gap_init();
    ble_svc_gatt_init();

    int rc = ble_gatts_count_cfg(gatt_svcs);
    if (rc != 0) {
        printf("gatts count config failed: %d\n", rc);
        return;
    }

    rc = ble_gatts_add_svcs(gatt_svcs);
    if (rc != 0) {
        printf("gatts_add_svcs failed: %d\n", rc);
        return;
    }

    if(nimble_port_init() != ESP_OK) {
        printf("Error\n");
        return;
    }
 
    rc = ble_svc_gap_device_name_set("ECExo");
    if(rc != 0) {
        printf("device name failed: %d\n", rc);
        return;
    }

    nimble_port_freertos_init(hostTask);
    xTaskCreate(notifyCounter, "notify", 4096, NULL, 5, NULL);
}

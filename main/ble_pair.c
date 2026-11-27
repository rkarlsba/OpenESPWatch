/*
 * Pairing security for the watch.
 *
 * LE Secure Connections with MITM protection and a display-yes/no IO
 * capability: when a peer tries to pair, NimBLE raises
 * BLE_GAP_EVENT_PASSKEY_ACTION with a numeric comparison. We show a
 * Yes/No prompt on the watch; the owner decides.
 */

#include "ble_pair.h"
#include "i18n.h"

#include <string.h>

#include "esp_log.h"
#include "host/ble_hs.h"
#include "host/ble_store.h"
#include "host/util/util.h"

#include "pair_dialog.h"

static const char *TAG = "ble_pair";

/* Context for a pending passkey action. */
typedef struct {
    uint16_t conn_handle;
    uint32_t numcmp;
} pair_pending_t;

static pair_pending_t s_pending = { .conn_handle = BLE_HS_CONN_HANDLE_NONE };

static void on_answer(bool accept, void *arg)
{
    pair_pending_t *p = (pair_pending_t *)arg;
    if (!accept) {
        ESP_LOGW(TAG, "owner rejected pairing, terminating");
        ble_gap_terminate(p->conn_handle, BLE_ERR_REM_USER_CONN_TERM);
    } else {
        ESP_LOGI(TAG, "owner accepted pairing");
        /* NUMCMP: accept by injecting the same number back. */
        int rc = ble_sm_inject_io(p->conn_handle, &(struct ble_sm_io){
            .action = BLE_SM_IOACT_NUMCMP,
            .numcmp_accept = 1,
        });
        if (rc != 0) {
            ESP_LOGW(TAG, "inject NUMCMP rc=%d", rc);
        }
    }
}

void ble_pair_passkey_event(struct ble_gap_event *event)
{
    uint16_t conn = event->passkey.conn_handle;

    switch (event->passkey.params.action) {
    case BLE_SM_IOACT_NUMCMP:
        s_pending.conn_handle = conn;
        s_pending.numcmp = event->passkey.params.numcmp;
        ESP_LOGI(TAG, "numeric comparison %lu", (unsigned long)s_pending.numcmp);
        {
            char peer[32];
            snprintf(peer, sizeof(peer), tr(S_PAIR_CODE), (unsigned long)s_pending.numcmp);
            pair_dialog_show(peer, on_answer, &s_pending);
        }
        break;
    case BLE_SM_IOACT_DISP:
        /* We have no keyboard; display-only is not usable for input. */
        ESP_LOGW(TAG, "DISP action with no keypad, rejecting");
        ble_gap_terminate(conn, BLE_ERR_AUTH_FAIL);
        break;
    default:
        ESP_LOGW(TAG, "unhandled passkey action %d", event->passkey.params.action);
        break;
    }
}

void ble_pair_init(void)
{
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_DISP_YES_NO;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 1;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ESP_LOGI(TAG, "security: SC + MITM, display yes/no");
}

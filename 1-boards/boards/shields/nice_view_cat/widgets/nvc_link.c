/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_link.c - tells the menu when the radio link to the right half comes up and when it is lost.
 * Without the right half the menu can be neither seen nor steered, so it closes when the link goes;
 * when the link comes back the right half is told the whole state again (nvc_left.c, the menu core).
 *
 * The left half has two kinds of Bluetooth connections: to the computers (there it is the
 * peripheral) and to the right half (there it is the central). Only the second kind counts here.
 * The callbacks run on a Bluetooth thread: they only note the state and leave the rest to a work
 * item of the system work queue, where the menu core lives.
 */

#include <zephyr/kernel.h>

#if IS_ENABLED(CONFIG_ZMK_SPLIT_BLE) && IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)

#include <zephyr/sys/atomic.h>
#include <zephyr/bluetooth/conn.h>

#include "nvc_left.h"

static atomic_t nvc_link_up = ATOMIC_INIT(0);

static void nvc_link_work_cb(struct k_work *work) {
    ARG_UNUSED(work);
    nvc_menu_link((uint32_t)atomic_get(&nvc_link_up));
}

static K_WORK_DEFINE(nvc_link_work, nvc_link_work_cb);

/* True for the connection to the right half. */
static bool nvc_link_is_split(struct bt_conn *conn) {
    struct bt_conn_info info;

    return bt_conn_get_info(conn, &info) == 0 && info.role == BT_CONN_ROLE_CENTRAL;
}

static void nvc_link_connected(struct bt_conn *conn, uint8_t err) {
    if (err != 0 || !nvc_link_is_split(conn)) {
        return;
    }
    atomic_set(&nvc_link_up, 1);
    k_work_submit(&nvc_link_work);
}

static void nvc_link_disconnected(struct bt_conn *conn, uint8_t reason) {
    ARG_UNUSED(reason);
    if (!nvc_link_is_split(conn)) {
        return;
    }
    atomic_set(&nvc_link_up, 0);
    k_work_submit(&nvc_link_work);
}

BT_CONN_CB_DEFINE(nvc_link_cb) = {
    .connected = nvc_link_connected,
    .disconnected = nvc_link_disconnected,
};

#endif /* IS_ENABLED(CONFIG_ZMK_SPLIT_BLE) && IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL) */

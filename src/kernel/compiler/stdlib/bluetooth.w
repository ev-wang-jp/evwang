// std/bluetooth.w — 标准库：蓝牙
// 宿主模式：WinBluetooth (Win) / BlueZ (Linux) / CoreBluetooth (macOS)
// 裸机/内核态：全函数 stub 空实现，编译不报错

// --- @extern 绑定（宿主模式生效，裸机被 stub） ---
@extern wptr w_bt_open();
@extern wvoid w_bt_close(wptr h);
@extern w32  w_bt_scan(wptr h, uw32 timeout_ms);
@extern uw64 w_bt_get_addr(wptr h, w32 idx);
@extern wstring w_bt_get_name(wptr h, w32 idx);
@extern wptr w_bt_connect(wptr h, uw64 addr);
@extern wvoid w_bt_disconnect(wptr h);
@extern w32  w_bt_send(wptr h, wptr data, w32 len);
@extern w32  w_bt_recv(wptr h, wptr buf, w32 cap);
@extern wptr w_ble_gatt_open(wptr h, uw64 svc_uuid_hi, uw64 svc_uuid_lo);
@extern w32  w_ble_char_read(wptr gatt, uw64 char_hi, uw64 char_lo, wptr buf, w32 cap);
@extern w32  w_ble_char_write(wptr gatt, uw64 char_hi, uw64 char_lo, wptr data, w32 len);

// --- 高层 API ---

// 打开蓝牙管理器
wptr bt_open() {
    return w_bt_open();
}

wvoid bt_close(wptr h) {
    w_bt_close(h);
}

w32 bt_scan(wptr h, uw32 timeout_ms) {
    return w_bt_scan(h, timeout_ms);
}

uw64 bt_addr_at(wptr h, w32 idx) {
    return w_bt_get_addr(h, idx);
}

wstring bt_name_at(wptr h, w32 idx) {
    return w_bt_get_name(h, idx);
}

wptr bt_connect(wptr mgr, uw64 addr) {
    return w_bt_connect(mgr, addr);
}

wvoid bt_disconnect(wptr conn) {
    w_bt_disconnect(conn);
}

w32 bt_send(wptr conn, wptr data, w32 len) {
    return w_bt_send(conn, data, len);
}

w32 bt_recv(wptr conn, wptr buf, w32 cap) {
    return w_bt_recv(conn, buf, cap);
}

// BLE GATT：128-bit UUID 拆为高低两个 uw64
wptr ble_gatt_open(wptr mgr, uw64 uuid_hi, uw64 uuid_lo) {
    return w_ble_gatt_open(mgr, uuid_hi, uuid_lo);
}

w32 ble_char_read(wptr gatt, uw64 cuuid_hi, uw64 cuuid_lo, wptr buf, w32 cap) {
    return w_ble_char_read(gatt, cuuid_hi, cuuid_lo, buf, cap);
}

w32 ble_char_write(wptr gatt, uw64 cuuid_hi, uw64 cuuid_lo, wptr data, w32 len) {
    return w_ble_char_write(gatt, cuuid_hi, cuuid_lo, data, len);
}
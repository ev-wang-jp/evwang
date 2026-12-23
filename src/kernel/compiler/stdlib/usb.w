// std/usb.w — 标准库：USB HID / 设备通信
// 宿主模式：hidapi / 系统 USB 栈；裸机/内核态 stub

@extern wptr w_usb_open(uw16 vid, uw16 pid);
@extern wvoid w_usb_close(wptr h);
@extern w32  w_usb_send(wptr h, wptr data, w32 len);
@extern w32  w_usb_recv(wptr h, wptr buf, w32 cap);
@extern w32  w_usb_ctrl(wptr h, uw8 bmRequestType, uw8 bRequest, uw16 wValue, uw16 wIndex);

wptr usb_open(uw16 vid, uw16 pid) { return w_usb_open(vid, pid); }
wvoid usb_close(wptr h) { w_usb_close(h); }
w32 usb_send(wptr h, wptr data, w32 len) { return w_usb_send(h, data, len); }
w32 usb_recv(wptr h, wptr buf, w32 cap) { return w_usb_recv(h, buf, cap); }
w32 usb_ctrl(wptr h, uw8 t, uw8 r, uw16 v, uw16 i) {
    return w_usb_ctrl(h, t, r, v, i);
}
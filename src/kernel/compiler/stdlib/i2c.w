// std/i2c.w — 标准库：I²C 总线
// 宿主模式：/dev/i2c-N (Linux) / SMBus (Windows) / IOKit (macOS)
// 裸机/内核态：stub

@extern wptr w_i2c_open(uw32 bus);
@extern wvoid w_i2c_close(wptr h);
@extern w32  w_i2c_write(wptr h, uw8 addr, wptr data, w32 len);
@extern w32  w_i2c_read(wptr h, uw8 addr, wptr buf, w32 cap);
@extern w32  w_i2c_reg_write(wptr h, uw8 addr, uw8 reg, w8 val);
@extern w8   w_i2c_reg_read(wptr h, uw8 addr, uw8 reg);

wptr i2c_open(uw32 bus) { return w_i2c_open(bus); }
wvoid i2c_close(wptr h) { w_i2c_close(h); }
w32 i2c_write(wptr h, uw8 addr, wptr data, w32 len) { return w_i2c_write(h, addr, data, len); }
w32 i2c_read(wptr h, uw8 addr, wptr buf, w32 cap) { return w_i2c_read(h, addr, buf, cap); }
w32 i2c_reg_write(wptr h, uw8 addr, uw8 reg, w8 val) { return w_i2c_reg_write(h, addr, reg, val); }
w8   i2c_reg_read(wptr h, uw8 addr, uw8 reg) { return w_i2c_reg_read(h, addr, reg); }
// std/spi.w — 标准库：SPI 总线
// 宿主模式：/dev/spidev-N (Linux) / 系统 SPI 栈；裸机 stub

@extern wptr w_spi_open(uw32 bus, uw32 cs);
@extern wvoid w_spi_close(wptr h);
@extern w32  w_spi_config(wptr h, uw8 mode, uw32 speed_hz, uw8 bits_per_word);
@extern w32  w_spi_transfer(wptr h, wptr tx, wptr rx, w32 len);

wptr spi_open(uw32 bus, uw32 cs) { return w_spi_open(bus, cs); }
wvoid spi_close(wptr h) { w_spi_close(h); }
w32 spi_config(wptr h, uw8 mode, uw32 speed, uw8 bpw) { return w_spi_config(h, mode, speed, bpw); }
w32 spi_transfer(wptr h, wptr tx, wptr rx, w32 len) { return w_spi_transfer(h, tx, rx, len); }
// std/img.w — 标准库：图像编解码 / 基本操作
// 宿主模式：stb_image / libpng / libjpeg；裸机：仅 BMP 支持
// 图像像素缓冲宿主用 GC 分配，裸机由 @extern 实现自行管理

@extern wptr w_img_load(wstring path, w32* out_w, w32* out_h, w32* out_ch);
@extern wptr w_img_load_mem(wptr buf, w32 len, w32* out_w, w32* out_h, w32* out_ch);
@extern wvoid w_img_free(wptr pixels);
@extern w32  w_img_save_bmp(wstring path, w32 w, w32 h, w32 channels, wptr pixels);

// 从文件加载图像，返回像素缓冲，宽高通道数通过 out 参数返回
wptr img_load(wstring path, w32* out_w, w32* out_h, w32* out_ch) {
    return w_img_load(path, out_w, out_h, out_ch);
}

// 从内存缓冲加载图像
wptr img_load_mem(wptr buf, w32 len, w32* out_w, w32* out_h, w32* out_ch) {
    return w_img_load_mem(buf, len, out_w, out_h, out_ch);
}

wvoid img_free(wptr pixels) { w_img_free(pixels); }

// 保存 BMP（裸机友好的无压缩格式）
w32 img_save_bmp(wstring path, w32 w, w32 h, w32 channels, wptr pixels) {
    return w_img_save_bmp(path, w, h, channels, pixels);
}

// RGB→灰度：L = 0.299*R + 0.587*G + 0.114*B
w8 rgb_to_gray(w8 r, w8 g, w8 b) {
    w32 v = (w32(r) * 299 + w32(g) * 587 + w32(b) * 114 + 500) / 1000;
    if (v > 255) v = 255;
    return w8(v);
}
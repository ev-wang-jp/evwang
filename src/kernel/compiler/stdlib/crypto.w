// std/crypto.w — 标准库：加密 / 哈希
// 宿主模式：OpenSSL / BCrypt (Win) / CommonCrypto (macOS) / libsodium
// 裸机/内核态：stub（如需裸机算法，纯软件实现见 runtime/crypto_impl.c）

@extern wvoid w_sha256(wptr inp, w32 len, wptr out_digest32);
@extern wvoid w_sha512(wptr inp, w32 len, wptr out_digest64);
@extern wvoid w_md5(wptr inp, w32 len, wptr out_digest16);
@extern wvoid w_crc32(wptr inp, w32 len, wptr out_crc4);
@extern wvoid w_aes_encrypt(wptr key16, wptr iv16, wptr inp, w32 len, wptr out);
@extern wvoid w_aes_decrypt(wptr key16, wptr iv16, wptr inp, w32 len, wptr out);

// SHA-256：输入任意长数据，输出 32 字节摘要
wvoid sha256(wptr data, w32 len, wptr out32) {
    w_sha256(data, len, out32);
}

wvoid sha512(wptr data, w32 len, wptr out64) {
    w_sha512(data, len, out64);
}

wvoid md5(wptr data, w32 len, wptr out16) {
    w_md5(data, len, out16);
}

// 计算 CRC-32，返回 uint32
uw32 crc32(wptr data, w32 len) {
    uw32 r = 0;
    w_crc32(data, len, &r);
    return r;
}

// AES-128-CBC：key/iv 各 16 字节，输入需 16 字节对齐
wvoid aes128_encrypt(wptr key16, wptr iv16, wptr inp, w32 len, wptr out) {
    w_aes_encrypt(key16, iv16, inp, len, out);
}

wvoid aes128_decrypt(wptr key16, wptr iv16, wptr inp, w32 len, wptr out) {
    w_aes_decrypt(key16, iv16, inp, len, out);
}
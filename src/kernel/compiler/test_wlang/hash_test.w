import std.hash;
import std.str;
import std.mem;

// M2 hash.w 端到端验证：SHA-256 / HMAC / Base64 / Hex
w32 main() {
    uw8 md[32];
    wstring hexb = "                                                                ";
    wstring hexc = "                                                                ";
    wstring b64 = "                                                                ";
    wstring b64d = "                                                                ";

    // ---- SHA-256("abc") ----
    sha256("abc", 3, md);
    hex_encode(md, 32, hexb, 65);
    if (strcmp(hexb, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") != 0) {
        puts("FAIL sha256 abc"); puts(hexb); return 0;
    }
    // ---- SHA-256("") ----
    sha256("", 0, md);
    hex_encode(md, 32, hexb, 65);
    if (strcmp(hexb, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") != 0) {
        puts("FAIL sha256 empty"); puts(hexb); return 0;
    }
    // ---- SHA-256("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") 单块 448bit ----
    sha256("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56, md);
    hex_encode(md, 32, hexb, 65);
    if (strcmp(hexb, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1") != 0) {
        puts("FAIL sha256 448bit"); puts(hexb); return 0;
    }
    // ---- SHA-256 多块 (1000*a 跨块) ----
    wstring big = "                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                        ";
    w32 bi = 0;
    while (bi < 1000) { big[bi] = 97; bi = bi + 1; }
    big[1000] = 0;
    sha256(big, 1000, md);
    hex_encode(md, 32, hexb, 65);
    if (strcmp(hexb, "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3") != 0) {
        puts("FAIL sha256 1000a"); puts(hexb); return 0;
    }
    puts("sha256 OK");

    // ---- HMAC-SHA256(key="key", msg=fox) ----
    hmac_sha256("key", 3, "The quick brown fox jumps over the lazy dog", 43, md);
    hex_encode(md, 32, hexb, 65);
    if (strcmp(hexb, "f7bc83f430538424b13298e6aa6fb143ef4d59a14946175997479dbc2d1a3cd8") != 0) {
        puts("FAIL hmac fox"); puts(hexb); return 0;
    }
    // ---- HMAC key �?64 字节：复�?RFC4231 test case 2 (key= 20*0x0b, data="Hi There") ----
    wstring k20 = "                                                                ";
    w32 ki = 0;
    while (ki < 20) { k20[ki] = 11; ki = ki + 1; }
    k20[20] = 0;
    hmac_sha256(k20, 20, "Hi There", 8, md);
    hex_encode(md, 32, hexb, 65);
    if (strcmp(hexb, "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7") != 0) {
        puts("FAIL hmac tc2"); puts(hexb); return 0;
    }
    puts("hmac OK");

    // ---- Base64 编码 ----
    if (base64_encode("abc", 3, b64, 64) != 4 || strcmp(b64, "YWJj") != 0) {
        puts("FAIL b64 encode abc"); puts(b64); return 0;
    }
    if (base64_encode("Hello, World!", 13, b64, 64) != 20 || strcmp(b64, "SGVsbG8sIFdvcmxkIQ==") != 0) {
        puts("FAIL b64 encode hello"); puts(b64); return 0;
    }
    if (base64_encode("M", 1, b64, 64) != 4 || strcmp(b64, "TQ==") != 0) {
        puts("FAIL b64 encode M"); return 0;
    }
    // ---- Base64 解码 ----
    w32 dl = base64_decode("SGVsbG8sIFdvcmxkIQ==", b64d, 64);
    if (dl != 13 || strncmp(b64d, "Hello, World!", 13) != 0) {
        puts("FAIL b64 decode hello"); return 0;
    }
    dl = base64_decode("TQ==", b64d, 64);
    if (dl != 1 || b64d[0] != 77) { puts("FAIL b64 decode M"); return 0; }
    // 填充去除后文本应无等�?
    base64_encode("M", 1, b64, 64);
    dl = base64_decode(b64, b64d, 64);
    if (dl != 1 || b64d[0] != 77) { puts("FAIL b64 roundtrip"); return 0; }
    puts("base64 OK");

    // ---- Hex 编码 ----
    uw8 hb[4];
    hb[0] = 0xde; hb[1] = 0xad; hb[2] = 0xbe; hb[3] = 0xef;
    hex_encode(hb, 4, hexc, 16);
    if (strcmp(hexc, "deadbeef") != 0) { puts("FAIL hex"); puts(hexc); return 0; }
    puts("hex OK");

    puts("hash OK");
    return 0;
}
import std.io;
import std.os;
import std.time;
import std.fs;
import std.net;

w32 main() {
    println("=== M3 win32 平台层测试 ===");

    // io
    print("io: print OK\n");
    print_int(12345);
    println("");
    print_hex(0x0A0B0C0D0E0F1020);
    println("");

    // os
    w32 p = pid();
    if (p > 0) println("os: pid OK");
    sleep(10);
    println("os: sleep OK");
    uw8 ev[512];
    w32 en = env_get("PATH", ev, 512);
    if (en > 0) println("os: env_get OK");
    w32 ac = argc();
    if (ac >= 1) println("os: argc OK");
    wstring a0 = argv0();
    if (a0 != 0) println("os: argv0 OK");
    wstring a1 = argv(0);
    if (a1 != 0) println("os: argv OK");
    w32 ec = last_err();
    if (ec == 0) println("os: last_err OK");

    // time
    uw64 ms = now_ms();
    uw64 sec = now_sec();
    if (sec > 1000) println("time: now_sec OK");
    uw8 tb[64];
    w32 tl = now_utc_string(tb, 64);
    if (tl > 18) {
        println("time: now_utc_string OK");
        print(tb);
        println("");
    }
    uw8 ts[64];
    w32 sl = add_seconds_utc_string(600, ts, 64);
    if (sl > 18) println("time: add_seconds OK");
    uw64 pu = parse_utc("2024-01-02 03:04:05.000");
    if (pu > 1000) println("time: parse_utc OK");
    sleep_ms(10);

    // fs
    wptr f = file_open_write("m3_tmp.txt");
    if (f != 0) {
        file_write(f, "hello m3", 8);
        file_close(f);
        println("fs: file_write OK");
    } else {
        println("fs: file_open_write FAIL");
    }
    wptr r = file_open("m3_tmp.txt");
    if (r != 0) {
        uw8 rb[32];
        w32 got = file_read(r, rb, 32);
        rb[got] = 0;
        file_close(r);
        if (got == 8) println("fs: file_read OK");
    }
    w64 sz = file_size("m3_tmp.txt");
    if (sz == 8) println("fs: file_size OK");
    if (file_exists("m3_tmp.txt") == 1) println("fs: file_exists OK");
    uw8 db[4096];
    w32 dl = dir_list(".", db, 4096);
    if (dl > 0) println("fs: dir_list OK");
    if (mkdir1("m3_dir_a") == 0) println("fs: mkdir1 OK");
    if (is_dir("m3_dir_a") == 1) println("fs: is_dir OK");
    if (rmdir("m3_dir_a") == 0) println("fs: rmdir OK");
    if (file_delete("m3_tmp.txt") == 0) println("fs: file_delete OK");
    uw8 cw[256];
    w32 cn = cwd(cw, 256);
    if (cn > 0) println("fs: cwd OK");

    // net 基础
    if (net_init() == 0) {
        println("net: net_init OK");
        w32 s = tcp_socket();
        if (s != -1) {
            println("net: tcp_socket OK");
            net_close(s);
        }
        net_cleanup();
    }

    println("=== M3 ALL DONE ===");
    return 0;
}
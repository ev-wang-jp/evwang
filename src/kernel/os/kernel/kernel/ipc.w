// ============================================================
// [KERNEL] IPC Primitives 消息队列原语
//     64 个消息队列，每个队列 8 个槽位 × 128 字节环形缓冲。
//     供执行体 IO 管理器 / 进程间通信使用，内核原语层只提供收发原语，
//     不承载协议语义（协议由执行体 io.w 定义）。
// ============================================================

w8 mq_data[65536];   // 64 队列 × 8 槽 × 128 字节
w64 mq_head[64];
w64 mq_tail[64];
w64 mq_count[64];
w64 mq_used[64];

void mq_init() {
    w64 i = 0;
    while (i < 64) {
        mq_head[i] = 0;
        mq_tail[i] = 0;
        mq_count[i] = 0;
        mq_used[i] = 0;
        i = i + 1;
    }
}

w64 mq_open() {
    w64 i = 0;
    while (i < 64) {
        if (mq_used[i] == 0) {
            mq_used[i] = 1;
            return i;
        }
        i = i + 1;
    }
    return 0xFFFFFFFFFFFFFFFF;
}

w64 mq_send(w64 q, wstring msg) {
    if (q >= 64 || mq_count[q] >= 8) {
        return 0;
    }
    w64 slot = mq_head[q];
    w64 base = q * 1024 + slot * 128;
    w64 i = 0;
    while (msg[i] != 0 && i < 127) {
        mq_data[base + i] = msg[i];
        i = i + 1;
    }
    mq_data[base + i] = 0;
    mq_head[q] = (slot + 1) & 7;
    mq_count[q] = mq_count[q] + 1;
    return 1;
}

w64 mq_recv(w64 q, wstring dst) {
    if (q >= 64 || mq_count[q] == 0) {
        return 0;
    }
    w64 slot = mq_tail[q];
    w64 base = q * 1024 + slot * 128;
    w64 i = 0;
    while (mq_data[base + i] != 0 && i < 127) {
        dst[i] = mq_data[base + i];
        i = i + 1;
    }
    dst[i] = 0;
    mq_tail[q] = (slot + 1) & 7;
    mq_count[q] = mq_count[q] - 1;
    return 1;
}

w64 mq_count_of(w64 q) {
    if (q >= 64) { return 0; }
    return mq_count[q];
}
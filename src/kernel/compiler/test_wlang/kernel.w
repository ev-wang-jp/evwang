@export w32 max = 1000;
w64 taskA[16];
w64 taskB[16];

w32 tick(w32 x) {
    return x + 1;
}

@noReturn @export void kmain() {
    w32 i = 0;
    while (i < max) { i = tick(i); }
    isr(tick, 0x20);        // 注册时钟中断门
    lidt();                 // 装载默认 IDT
    outb(0x3F8, 'w');       // COM1 打印一个字符
    swap_ctx(taskA, taskB); // 任务上下文切换原语
    asm("cli");             // 关中断进停机
    while (1) { asm("hlt"); }
    return;
}
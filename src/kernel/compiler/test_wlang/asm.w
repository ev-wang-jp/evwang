@export w32 main() {
    asm("nop");          // 90
    asm("pause");        // F3 90
    println("asm nop/pause OK");
    w32 x = 6;
    x = x * 7 + 1;
    if (x == 43) println("arith OK");
    else println("FAIL arith");
    return 0;
}
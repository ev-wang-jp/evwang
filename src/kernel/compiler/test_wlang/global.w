w32 counter = 40;
w64 big = 0x1122334455667788;

@export w32 main() {
    counter = counter + 2;
    if (counter != 42) { println("FAIL global"); return 0; }
    counter = 0;
    if (counter != 0) { println("FAIL rezero"); return 0; }
    if (big != 0x1122334455667788) { println("FAIL big"); return 0; }
    big = 100;
    if (big != 100) { println("FAIL big2"); return 0; }
    println("globals OK");
    return 0;
}
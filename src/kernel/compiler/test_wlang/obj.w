@packed obj RegBlock {
    uw8 ctrl;
    uw8 stat;
    w32 data;
}

@export w32 main() {
    w32 n = sizeof(RegBlock);
    w32 off = @of(RegBlock, data);
    if (n == 6) println("sizeof=6 OK");
    else println("FAIL sizeof");
    if (off == 2) println("@of(data)=2 OK");
    else println("FAIL @of");
    return 0;
}
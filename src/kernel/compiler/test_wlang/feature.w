w32 main() {
    wptr p = gc new w32;
    if (p != 0) println("gc new OK");
    else println("FAIL gc new");

    gc collect;
    println("gc collect OK");
    return 0;
}
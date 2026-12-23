fn identity<T>(T x) -> T {
    return x;
}

fn addPair<T>(T a, T b) -> T {
    return a + b;
}

@export w32 main() {
    w32 r1 = identity(7);
    w32 r2 = addPair(3, 4);
    if (r1 == 7) println("identity OK");
    else println("FAIL identity");
    if (r2 == 7) println("addPair OK");
    else println("FAIL addPair");
    return 0;
}
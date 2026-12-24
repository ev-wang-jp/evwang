obj Point {
    w32 x;
    w32 y;
}

w32 main() {
    w32 arr[5];
    arr[0] = 10;
    arr[1] = 20;
    arr[2] = arr[0] + arr[1];
    if (arr[2] != 30) return 1;
    if (arr[0] != 10) return 2;
    if (arr[1] != 20) return 3;

    wptr p = gc new Point;
    p.x = 5;
    p.y = 7;
    if (p.x != 5) return 4;
    if (p.y != 7) return 5;
    if (p.x + p.y != 12) return 6;

    return 0;
}
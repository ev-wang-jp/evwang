// std/math.w — 标准库：数学与算法
// 纯 w 实现，无需底层绑定。

// 绝对值
w32 abs(w32 x) {
    if (x < 0) return -x;
    return x;
}

// 最大值
w32 max(w32 a, w32 b) {
    if (a > b) return a;
    return b;
}

// 最小值
w32 min(w32 a, w32 b) {
    if (a < b) return a;
    return b;
}

// 幂（仅非负整数指数）
w64 pow(w32 base, w32 exp) {
    w64 r = 1;
    w32 i = 0;
    while (i < exp) {
        r = r * base;
        i = i + 1;
    }
    return r;
}

// 阶乘
w64 fact(w32 n) {
    w64 r = 1;
    w32 i = 1;
    while (i <= n) {
        r = r * i;
        i = i + 1;
    }
    return r;
}

// 最大公约数（辗转相除）
w32 gcd(w32 a, w32 b) {
    while (b != 0) {
        w32 t = a % b;
        a = b;
        b = t;
    }
    return a;
}

// 限幅：将 v 限制在 [lo, hi]
w32 clamp(w32 v, w32 lo, w32 hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

// 最小公倍数（a*b/gcd，先除后乘避免溢出）
w32 lcm(w32 a, w32 b) {
    if (a == 0 || b == 0) return 0;
    return a / gcd(a, b) * b;
}

// 是否为偶数（负数按补码末位判定）
w32 iseven(w32 v) {
    return (v & 1) == 0;
}

// 是否为奇数
w32 isodd(w32 v) {
    return (v & 1) == 1;
}

// 是否为素数；v<2 返回 0
w32 isprime(w32 v) {
    w32 i = 0;
    if (v < 2) return 0;
    if (v == 2) return 1;
    if (v % 2 == 0) return 0;
    i = 3;
    while (i <= sqrti(v)) {
        if (v % i == 0) return 0;
        i = i + 2;
    }
    return 1;
}

// 快速幂（uw64 基，uw32 指数，<EXP 非负指数或 0）
uw64 ipow(uw64 base, uw32 exp) {
    uw64 r = 1;
    while (exp != 0) {
        if ((exp & 1) != 0) r = r * base;
        base = base * base;
        exp = exp >> 1;
    }
    return r;
}

// 整数平方根：返回 floor(sqrt(v))；v<0 返回 0
w32 sqrti(w32 v) {
    if (v < 0) return 0;
    w64 x = v;
    w64 r = 0;
    w64 b = 1 << 30;
    while (b > x) {
        b = b >> 2;
    }
    while (b != 0) {
        if (x >= r + b) {
            x = x - r - b;
            r = (r >> 1) + b;
        } else {
            r = r >> 1;
        }
        b = b >> 2;
    }
    return w32(r);
}

// 64 位最小值
w64 min64(w64 a, w64 b) {
    if (a < b) return a;
    return b;
}

// 64 位最大值
w64 max64(w64 a, w64 b) {
    if (a > b) return a;
    return b;
}
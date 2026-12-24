// Calls: six arguments, calls inside calls, calls inside arguments.
// expect: 9
// expect: 10
// expect: 5
// expect: 21
// expect: 10
// expect: 9
int max6(int a, int b, int c, int d, int e, int f) {
    int m = a;
    if (b > m) m = b;
    if (c > m) m = c;
    if (d > m) m = d;
    if (e > m) m = e;
    if (f > m) m = f;
    return m;
}

int add(int a, int b) { return a + b; }

int triple(int x) { return add(add(x, x), x); }

int main() {
    print(max6(3, 9, 2, 7, 5, 1));
    print(max6(10, 9, 8, 7, 6, 5));
    print(add(2, 3));
    print(triple(7));
    print(add(add(1, 2), add(3, 4)));
    print(triple(add(1, 2)));
    return 0;
}

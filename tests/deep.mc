// Deep recursion, and calls sitting inside a larger expression (the stack is
// pushed to an odd depth there, which is where a missing 16-byte alignment
// would show up as a crash in printf).
// expect: 500500
// expect: 6
// expect: 21
// expect: -3
int sum(int n) {
    if (n == 0) return 0;
    return n + sum(n - 1);
}

int add(int a, int b) { return a + b; }

int main() {
    print(sum(1000));
    print(1 + add(2, 3));
    print(add(1, 2) * add(3, 4));
    print(-5 + 2);
    return 0;
}

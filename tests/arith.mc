// Arithmetic, precedence and comparisons.
// expect: 42
// expect: 8
// expect: 2
// expect: 58
// expect: 7
// expect: 9
// expect: 7
// expect: -5
// expect: 2
// expect: 1
// expect: 1
// expect: 0
// expect: 1
// expect: 0
int main() {
    int a = 6 * 7;
    print(a);
    print(a / 5);
    print(a % 5);
    print(-a + 100);
    print(1 + 2 * 3);
    print((1 + 2) * 3);
    print(100 / 7 / 2);
    print(2 - 3 - 4);
    print(10 % 3 * 2);
    print(1 < 2);
    print(2 <= 2);
    print(3 != 3);
    print(!0);
    print(!5);
    return 0;
}

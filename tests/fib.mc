// Recursion, and a loop that does the same job.
// expect: 6765
// expect: 0
// expect: 3628800
// expect: 1
int fib(int n) {
    if (n < 2) return n;
    return fib(n - 1) + fib(n - 2);
}

int fact(int n) {
    int acc = 1;
    while (n > 1) {
        acc = acc * n;
        n = n - 1;
    }
    return acc;
}

int main() {
    print(fib(20));
    print(fib(0));
    print(fact(10));
    print(fact(1));
    return 0;
}

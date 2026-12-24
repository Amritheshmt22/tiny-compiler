// fib(32) - the same program in tinyc and in C, to compare generated code.
// expect: 2178309
int fib(int n) {
    if (n < 2) return n;
    return fib(n - 1) + fib(n - 2);
}

int main() {
    print(fib(32));
    return 0;
}

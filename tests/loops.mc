// Nested loops, and Euclid's algorithm.
// expect: 5050
// expect: 25
// expect: 6
// expect: 1
int gcd(int a, int b) {
    while (b != 0) {
        int t = b;
        b = a % b;
        a = t;
    }
    return a;
}

int main() {
    int sum = 0;
    int i = 1;
    while (i <= 100) {
        sum = sum + i;
        i = i + 1;
    }
    print(sum);

    int total = 0;
    int r = 0;
    while (r < 5) {
        int c = 0;
        while (c < 5) {
            total = total + 1;
            c = c + 1;
        }
        r = r + 1;
    }
    print(total);

    print(gcd(48, 18));
    print(gcd(17, 5));
    return 0;
}

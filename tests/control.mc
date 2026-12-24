// if/else chains, and the return value becoming the exit status.
// expect: -1
// expect: 0
// expect: 1
// expect: 2
// expect: 10
// expect-exit: 3
int classify(int n) {
    if (n < 0) return -1;
    else if (n == 0) return 0;
    else if (n < 10) return 1;
    else return 2;
}

int main() {
    print(classify(-5));
    print(classify(0));
    print(classify(7));
    print(classify(70));

    int i = 0;
    int hits = 0;
    while (i < 20) {
        if (i % 2 == 0) {
            hits = hits + 1;
        } else {
            hits = hits;
        }
        i = i + 1;
    }
    print(hits);
    return 3;
}

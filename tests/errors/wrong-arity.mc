// expect-error: takes 2 arguments but 3 were given
int add(int a, int b) { return a + b; }

int main() {
    print(add(1, 2, 3));
    return 0;
}

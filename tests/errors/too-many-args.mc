// expect-error: takes 1 argument but 7 were given
int f(int a) { return a; }

int main() {
    return f(1, 2, 3, 4, 5, 6, 7);
}

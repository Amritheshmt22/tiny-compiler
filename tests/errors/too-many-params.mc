// expect-error: at most 6 parameters
int h(int a, int b, int c, int d, int e, int f, int g) {
    return a;
}

int main() {
    return h(1, 2, 3, 4, 5, 6, 7);
}

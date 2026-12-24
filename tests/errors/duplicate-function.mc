// expect-error: defined more than once
int f(int a) { return a; }
int f(int a) { return a + 1; }
int main() { return f(1); }

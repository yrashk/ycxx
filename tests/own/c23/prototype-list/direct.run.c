// N3096 6.7 and 6.7.6.3. Each prototype has its own parameter list.
int add(int x, int y), step(int x), add(int, int), base(void);

int main(void) {
    return add(step(2), base()) != 12;
}

int add(int a, int b) { return a + b; }
int step(int n) { return n + 1; }
int base(void) { return 9; }

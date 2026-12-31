// N3220 6.3.1.2, 6.5.5 and 6.7.3.3. Each volatile input contributes a separate bit.
// XFAIL: clang #3840 Clang produces 4 instead of 7 for these inputs.
// EXIT: 7
enum Switch : bool { off, on };
int main(void) {
    volatile int a = 8;
    volatile int b = -4;
    volatile int c = 3;
    volatile int d = 0;
    return (enum Switch)a + 2 * (enum Switch)b + 4 * (enum Switch)c + 8 * (enum Switch)d;
}

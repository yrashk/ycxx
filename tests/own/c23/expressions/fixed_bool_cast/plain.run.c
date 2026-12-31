// N3220 6.3.1.2 and 6.5.5. Adjacent control using ordinary bool.
// EXIT: 7
int main(void) {
    volatile int a = 8;
    volatile int b = -4;
    volatile int c = 3;
    volatile int d = 0;
    return (bool)a + 2 * (bool)b + 4 * (bool)c + 8 * (bool)d;
}

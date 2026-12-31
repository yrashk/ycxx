// N3220 6.5.3.5 and 6.5.5. The conversion uses the old value and increments once.
// EXIT: 0
enum Gate : bool { closed, open_gate };
int main(void) {
    volatile int input = 0;
    int first = (enum Gate)input++;
    int second = (enum Gate)input++;
    if (first != 0) return 1;
    if (second != 1) return 2;
    if (input != 2) return 3;
    return 0;
}

// N3096 6.5.3.4 and 6.8.4.2. The final operand has character type.
int main(void) {
    switch (1) {
    case sizeof((void)0, (char)1):
        return 0;
    default:
        return 1;
    }
}

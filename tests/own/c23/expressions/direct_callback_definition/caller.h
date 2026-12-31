int main(void) {
    if (apply(observe, -5) != -16 || calls != 1 || last != -5) return 1;
    if (reverse(observe, 0) != -1 || calls != 2 || last != 0) return 2;
    if (shadow(14, observe) != 41 || calls != 3 || last != 14) return 3;
    return 0;
}

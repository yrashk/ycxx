// N3096 §6.5.16. Each outer operator consumes the converted inner value.
int main(void) {
    unsigned char low = 255;
    int factor = 4;
    int total = 50;
    int result = total -= factor *= low += 4;
    if (low != 3 || factor != 12) return 1;
    if (total != 38 || result != 38) return 2;
    return 0;
}

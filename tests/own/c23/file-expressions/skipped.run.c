// N3096 6.6 and 6.7.10. Only selected operands contribute to the values.
static int choices[] = {0 && 1 / 0, 1 || 1 / 0, 0 ? 1 / 0 : 7, 1 ? 4 : 1 / 0};

int main(void) {
    return choices[0] != 0 || choices[1] != 1 || choices[2] != 7 || choices[3] != 4;
}

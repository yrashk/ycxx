// N3096 6.3.1.2-3 and 6.7.10. Convert each operand to the scalar element type.
static const bool flags[3] = {{256}, {}, {-3,}};
unsigned int masks[] = {{-1,}, {0}, {3 + 4}};

int main(void) {
    if (!flags[0] || flags[1] || !flags[2]) return 1;
    return masks[0] != ~0u || masks[1] || masks[2] != 7;
}

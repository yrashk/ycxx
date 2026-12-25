int main(void) {
    struct Step s = {Add};
    int out = 0;
    if (!apply(&s, 7, 13, &out) || out != 20) return 1;
    s.action = Subtract;
    if (!apply(&s, 7, 13, &out) || out != -6) return 2;
    if (chain() != -8) return 3;
    if (shadow(41, &out) != 37 || out != 41) return 4;
    return shadow(-3, &out) != -7 || out != -3;
}

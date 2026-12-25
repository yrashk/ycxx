int main(void) {
    struct Packet a = {13, {.delta = -19}, 25};
    struct Packet b = {13, {.span = {7, -41, 83}}, 25};
    if (scalar(&a) != -19) return 1;
    if (nested(&b) != 83 || origin(&b) != -41) return 2;
    struct Packet c = {13, {.span = {7, -41, -17}}, 25};
    if (nested(&c) != -17 || origin(&c) != -41) return 3;
    return b.delta != 13 || b.data.span.guard != 7 || b.end != 25;
}

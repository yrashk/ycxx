int main(void) {
    struct First first = {};
    struct Last last = {};
    first.a[0] = -313;
    last.a[0] = -331;
    last.a[1] = 337;
    last.a[2] = -347;
    return after8(101, -102, 103, -104, 105, -106, 107, -108,
                  first, 317, last, 349);
}

// N3096 6.5.7, 6.5.15 and 6.6p8. Move each bit into the opposite byte.
#define MASK(n) ((n) < 8 ? ((1 << (n)) << 8) : ((1 << (n)) >> 8))
enum {
    M0 = MASK(0), M1 = MASK(1), M2 = MASK(2), M3 = MASK(3),
    M4 = MASK(4), M5 = MASK(5), M6 = MASK(6), M7 = MASK(7),
    M8 = MASK(8), M9 = MASK(9), M10 = MASK(10), M11 = MASK(11)
};
static_assert(M0 == 256 && M1 == 512 && M2 == 1024 && M3 == 2048);
static_assert(M4 == 4096 && M5 == 8192 && M6 == 16384 && M7 == 32768);
static_assert(M8 == 1 && M9 == 2 && M10 == 4 && M11 == 8);

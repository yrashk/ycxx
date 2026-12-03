// The library of an explicit dynamic link (-nostdlib --dynamic-linker).
static int adjustment = 7;
extern "C" int score(int value) { return value + adjustment; }

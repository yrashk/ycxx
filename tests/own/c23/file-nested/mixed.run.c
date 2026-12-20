// N3096 6.6 and 6.7.6.1. Each address names an earlier declarator.
int value = 7, *slot = &value, **outer = &slot;
static int alternate = 13;

int main(void) {
    if (outer != &slot || *outer != &value || **outer != 7) return 1;
    *outer = &alternate;
    **outer = 29;
    return slot != &alternate || alternate != 29 || value != 7;
}

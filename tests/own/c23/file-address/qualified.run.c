// N3096 6.7.3 and 6.7.10. Pointee and pointer qualification are independent.
static const int limit = 17;
const int *const ceiling = {&limit};
unsigned int count = 7;
static unsigned int *const fixed = (&count);
const unsigned int *view = &count;

int main(void) {
    if (ceiling != &limit || *ceiling != 17) return 1;
    if (fixed != view || *view != 7) return 2;
    *fixed = 41;
    return *view != 41 || count != 41;
}

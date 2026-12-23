// N3096 6.2.1 and 6.2.3. Hiding the ordinary typedef leaves the tag available.
struct Entry { int value; };
typedef int Entry;
int reserve(void) {
    struct Entry Entry;
    struct Entry spare;
    return 0;
}

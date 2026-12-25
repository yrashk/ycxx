// GNU asm labels and N3096 5.1.1.2, 6.4.5 and 6.7.6.3. The joined label precedes both attributes.
typedef unsigned long Capacity;
extern int describe(int code, char *buffer, Capacity size)
    __asm__("" "wire_" "describe")
    __attribute__((__nothrow__))
    __attribute__((__nonnull__(2)));
extern int describe(int, char *, Capacity);

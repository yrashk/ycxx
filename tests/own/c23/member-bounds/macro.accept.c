// N3220 6.10.5 and 6.6p8. Parentheses keep the addition inside the shift count.
#define CAPACITY(n) (1 << ((n) + 1))
struct Ring {
    int items[CAPACITY(2)];
    int used;
};

// N3096 §§6.2.7p3–4, 6.7.6.2p6. Later omissions preserve the composite bound.
extern int forward[];
extern int forward[4];
static_assert(sizeof forward == 4 * sizeof(int));
extern int forward[];
static_assert(sizeof forward == 4 * sizeof(int));

extern int reverse[5];
extern int reverse[];
static_assert(sizeof reverse == 5 * sizeof(int));

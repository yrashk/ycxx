// N3220 6.2.1p7 and 6.7.3.4p4-5. Completion preserves the earlier tag identity.
struct Page;
const struct Page *current(void);
struct Page { int number; };
struct Page const *current(void);

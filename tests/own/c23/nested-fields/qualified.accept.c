// N3220 6.7.3.2p11, 6.7.4.1 and 6.7.9p3. Qualifiers apply to the complete member type.
struct Reading { int value; };
typedef struct {
    const struct Reading initial;
    struct Reading volatile current;
} Monitor;

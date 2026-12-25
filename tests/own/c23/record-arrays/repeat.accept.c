// N3220 6.7.3.4p1 and 6.7.7.3p6. Both declarations specify the same qualified array.
typedef struct Event { int id; char flag; } Slot;
struct Buffer { const Slot entries[1 + 2]; };
struct Buffer { const struct Event entries[3]; };

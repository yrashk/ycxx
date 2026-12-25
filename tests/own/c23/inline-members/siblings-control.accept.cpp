// [class.mem] and [class.nest]. Each named member introduces a separate nested class.
typedef struct {
    struct { int value; } first;
    struct { int value; } second;
    char value;
} Pair;

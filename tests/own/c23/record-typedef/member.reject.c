// N3096 6.7. A member name cannot be declared twice in the same structure.
typedef struct {
    int value;
    long value; //! error:10
} Pair;

// N3220 6.2.5p25 and 6.7.9p3. The qualified element retains the complete type's trailing padding.
typedef struct { int id; char flag; } Item;
typedef Item Element;
struct Batch {
    char prefix;
    const Element entries[3];
    int tail;
};

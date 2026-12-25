// N3220 6.6p8 and 6.7.7.3p1-4. Both macros contribute to the array's fixed extent.
#define FIRST 852
#define SECOND 592
typedef struct { unsigned char kind; unsigned char flags; unsigned short index; } Entry;
struct Table {
    unsigned short work[288];
    Entry entries[FIRST + SECOND];
    int valid;
};

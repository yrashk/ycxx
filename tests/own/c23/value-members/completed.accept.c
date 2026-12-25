// N3220 6.7.3.4p4-5 and 6.7.9p3. The definition completes the previously aliased type.
typedef struct Block Storage;
struct Block { int items[2]; };
struct Buffer {
    char mode;
    Storage content;
    int used;
};

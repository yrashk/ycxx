// N3220 6.7.3.2p16-19 and 6.7.9p3. The member contains the complete unnamed structure.
typedef struct { int id; char code; } Label;
struct Entry {
    char kind;
    Label label;
    short revision;
};

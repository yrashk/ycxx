// [class.mem] and [dcl.typedef]. The unnamed class is complete before its use as a member.
typedef struct { int id; char code; } Label;
struct Entry {
    char kind;
    Label label;
    short revision;
};

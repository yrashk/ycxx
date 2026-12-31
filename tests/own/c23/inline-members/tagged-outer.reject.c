// N3220 6.2.3 and 6.7.1. Both declarators belong to the enclosing structure.
struct Segment {
    struct { int code; } item;
    union { long serial; } item; //! error:28
};

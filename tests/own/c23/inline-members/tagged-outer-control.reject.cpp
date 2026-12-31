// [class.mem]. Both declarators belong to the enclosing class.
struct Segment {
    struct { int code; } item;
    union { long serial; } item; //! error:28
};

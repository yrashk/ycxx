// [class.union.anon]. The anonymous union introduces status into the enclosing class.
struct Packet {
    union { int code; int status; };
    int status; //! error:9
};

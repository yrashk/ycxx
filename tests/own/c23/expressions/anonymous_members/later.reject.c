// N3096 6.2.3 and 6.7.2.1. The promoted union name is already in use.
struct Packet {
    union { int code; int status; };
    int status; //! error:9
};

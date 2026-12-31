// N3096 6.2.3 and 6.7.2.1. Separate children cannot promote the same name.
struct Packet {
    struct { int key; };
    union { int value; int key; }; //! error:28
};

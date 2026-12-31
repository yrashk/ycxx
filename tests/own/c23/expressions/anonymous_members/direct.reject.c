// N3096 6.2.3 and 6.7.2.1. The promoted member conflicts with an earlier direct member.
struct Packet {
    int id;
    struct { int id; }; //! error:18
};

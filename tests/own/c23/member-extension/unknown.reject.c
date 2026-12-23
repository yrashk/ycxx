// N3096 6.7.2.1. The prefix cannot introduce a missing typedef name.
struct Packet {
    int lead;
    __extension__ __extension__ Missing code; //! error:33
    int end;
};

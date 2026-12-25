// N3096 6.7.2.1p3, 6.7.2.3p11,13 and 6.7.6.2p1. Only the pointers need to be complete.
struct Device;
struct Bus {
    struct Device *active;
    struct Device *ports[4];
};

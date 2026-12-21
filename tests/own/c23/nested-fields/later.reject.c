// N3220 6.7.3.2p3 and 6.7.3.4p5. A later definition cannot complete the member in time.
struct Pack {
    struct Unit item; //! error:17
};
struct Unit { int count; };

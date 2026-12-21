// N3220 6.7.3.2p3 and 6.7.3.4p5. The containing type is still incomplete.
struct Nest {
    struct Nest inner; //! error:17
};

// [class.mem]. The non-static data member would have incomplete type.
struct Nest {
    struct Nest inner; //! error:17
};

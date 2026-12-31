// N3220 6.2.1. A later enumerator has no binding yet.
enum Stage : unsigned char {
    early = late, //! error:13
    late = 4
};

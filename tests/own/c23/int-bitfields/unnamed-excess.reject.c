// N3096 6.7.10. Only two named members can receive initializers.
// FLAGS: -pedantic-errors
struct Marker { int first; unsigned : 3; unsigned : 0; int last; };
struct Marker sample = {11, 29, 47}; //! error:33

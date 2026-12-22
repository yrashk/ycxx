// N3220 6.2.7p1 and 6.7.3.4p1. The explicit integer types differ at equal width.
struct State { signed int flags:24; };
struct State { unsigned int flags:24; }; //! error:8

// N3220 6.2.7p1 and 6.7.3.4p1. Both widths leave the next byte at the same offset.
struct State { unsigned int flags:23; char next; };
struct State { unsigned int flags:24; char next; }; //! error:8

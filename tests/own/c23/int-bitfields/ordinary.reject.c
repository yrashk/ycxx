// N3220 6.2.7p1 and 6.7.3.4p1. A full-width bit-field still differs from an ordinary member.
struct State { unsigned int flags:32; };
struct State { unsigned int flags; }; //! error:8

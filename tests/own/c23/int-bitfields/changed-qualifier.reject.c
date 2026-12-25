// N3220 6.2.7p1 and 6.7.3.4p1. A matching width does not erase volatile.
struct State { const volatile int flags:24; };
struct State { const int flags:24; }; //! error:8

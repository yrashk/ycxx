// N3096 6.2.7, 6.7.2.3 and 6.7.6.1. Only the pointer loses volatile.
typedef int Poll(int);
struct Watch { Poll *const volatile check; };
struct Watch { Poll *const check; }; //! error:8

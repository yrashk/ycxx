// N3220 6.7.3.4p1,4 and 6.2.7p1. Each member must have a counterpart.
struct Pair { int low; int high; };
struct Pair { int low; }; //! error:8

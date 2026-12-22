// N3220 6.7.3.4p1,4 and 6.2.7p1. The second member must keep its type.
struct Pair { int low; int high; };
struct Pair { int low; long high; }; //! error:8

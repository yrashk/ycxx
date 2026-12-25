// N3220 6.7.3.4p1,4 and 6.2.7p1. Corresponding named members must keep their names.
struct Pair { int low; int high; };
struct Pair { int low; int peak; }; //! error:8

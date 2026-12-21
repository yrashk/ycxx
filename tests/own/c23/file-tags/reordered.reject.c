// N3220 6.7.3.4p1,4 and 6.2.7p1. Structure member order matters even for identical types.
struct Pair { int low; int high; };
struct Pair { int high; int low; }; //! error:8

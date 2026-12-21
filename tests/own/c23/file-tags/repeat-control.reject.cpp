// [basic.def.odr]. A class cannot be defined twice in one translation unit.
struct Pair { int low; int high; };
struct Pair { int low; int high; }; //! error:8

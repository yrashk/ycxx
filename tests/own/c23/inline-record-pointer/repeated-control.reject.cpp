// [basic.def.odr]. A second class definition in the same translation unit is invalid.
struct Node { int value; } *p;
struct Other { int x; int y; };
struct Node { int value; }; //! error

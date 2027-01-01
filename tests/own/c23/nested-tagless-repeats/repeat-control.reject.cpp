// [basic.def.odr]. A second class definition is forbidden even with identical members.
struct S { struct { int x; } w; };
struct S { struct { int x; } w; }; //! error

// XFAIL: clang Clang accepts replacing the enum field with its compatible integer (#3855).
typedef enum { vent_low = -7, vent_high = 1 } Vent;
struct Duct { Vent opening; };
struct Duct { int opening; };  //! error:8

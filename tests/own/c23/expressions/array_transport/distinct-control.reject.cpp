// [dcl.link]. The C linkage function cannot be overloaded on the wrapper type.
struct Item { int x; int y; };
struct East { Item elements[2]; };
struct West { Item elements[2]; };
extern "C" int submit(East);
extern "C" int submit(West value) { return 0; } //! error:16

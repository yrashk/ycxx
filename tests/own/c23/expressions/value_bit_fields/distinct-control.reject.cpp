// [dcl.link]. The C linkage declaration cannot be overloaded with a different tag.
struct North { signed int code : 13; unsigned int gate : 7; };
struct South { signed int code : 13; unsigned int gate : 7; };
extern "C" int inspect(North);
extern "C" int inspect(South value) { return value.code; } //! error

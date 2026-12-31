// [dcl.link]. C linkage prevents overloading on the union tag.
union Front { int x; int y; };
union Back { int x; int y; };
extern "C" int fetch(Front);
extern "C" int fetch(Back value) { return value.y; } //! error:16

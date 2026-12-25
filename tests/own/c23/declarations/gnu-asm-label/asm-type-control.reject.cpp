// [dcl.link]. A common GNU assembler name cannot make these C-linkage declarations compatible.
extern "C" int bridge(int) __asm__("wire_step");
extern "C" int bridge(long) __asm__("wire_step"); //! error

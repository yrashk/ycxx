// N3096 6.2.7 and 6.7.2.3. Equal alignment cannot hide different element types.
struct Frame { int length; signed char text[]; };
struct Frame { int length; unsigned char text[]; }; //! error:8

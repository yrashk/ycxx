// N3096 6.7.10. Retain the known bound across the typedef spelling.
typedef unsigned short Code;
extern Code values[2];
unsigned short values[] = {1, 2, 3}; //! error:34

// N3220 6.2.1p4,7 and 6.7.3.4p12. The first type specifier introduces a file-scope tag.
typedef struct Cell *Link;
struct Cell { int value; };
typedef struct Cell *Link;

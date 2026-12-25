// N3220 6.7.7.4p14. Only the outer pointer qualifier drops from a parameter type.
typedef struct { int status; } Record;
typedef Record *const Fixed;
typedef Record *Cursor;
int check(Fixed);
int check(Cursor);

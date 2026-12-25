// N3096 6.5.16.1. The first element retains const qualification.
const char text[] = "abc";
char *p = text; //! error

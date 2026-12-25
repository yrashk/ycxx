// N3096 6.2.3 and 6.7.2.1. Both declarators introduce members in the same namespace.
typedef char *Label;
struct Entry { Label title, title; }; //! error:29

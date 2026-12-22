// N3220 6.7.1p5 and 6.7.7.4p14. The callback result loses pointee const.
typedef const char *(*Lookup)(int);
int install(Lookup);
int install(char *(*lookup)(int)); //! error:5

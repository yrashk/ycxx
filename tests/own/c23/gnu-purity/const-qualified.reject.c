// N3220 4p6 and 6.7.13.1. The GNU list requires an unqualified name.
int inspect(int) __attribute__((gnu::const)); //! error

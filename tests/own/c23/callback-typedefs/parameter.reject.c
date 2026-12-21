// N3220 6.7.1p4 and 6.7.7.4p14. The second parameter changes type.
typedef int (*Compare)(int, int);
typedef int (*Compare)(int, long); //! error:15

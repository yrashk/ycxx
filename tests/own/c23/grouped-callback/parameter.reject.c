// N3220 6.7.1p5 and 6.7.7.4p14. Outer adjustment preserves the nested pointee type.
typedef int (*Visit)(int *);
int record(int (*visit)(const int *));
int record(Visit); //! error:5

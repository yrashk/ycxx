// [dcl.fct] and [dcl.link]. C linkage disallows overloading on pointee const.
extern "C" int inspect(int n, const int values[]);
extern "C" int inspect(int, int *); //! error:16

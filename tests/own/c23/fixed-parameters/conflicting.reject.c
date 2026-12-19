// N3220 6.7.7.4p6,p14. Pointee qualification affects compatibility.
int inspect(const int values[4]);
int inspect(int *values); //! error

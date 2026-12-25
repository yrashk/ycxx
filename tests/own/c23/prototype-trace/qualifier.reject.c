// N3220 6.7.7.4p6,14. Array adjustment preserves the element qualifier.
int inspect(int n, const int values[n]);
int inspect(int, int *); //! error:5

// N3220 6.2.1p4,7. A parameter from the previous prototype is out of scope.
int inspect(int count, const int values[count]);
int inspect(int n, const int values[count]); //! error:37

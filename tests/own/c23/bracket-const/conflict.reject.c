// N3096 6.7.6.3p14. Pointee qualifiers survive adjustment for compatibility.
int inspect(const int values[const 2]);
int inspect(int *values); //! error

// N3220 6.7.7.3p4-5 and 6.7.7.4p6,14. The three bounds yield the same pointer type.
int inspect(int n, const int values[]);
int inspect(int n, const int values[*]);
int inspect(int n, const int values[n]);
int inspect(int, const int *);

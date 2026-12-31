// N3220 6.2.1 and 6.7.7.4. The parameter's own declarator precedes its scope.
enum { Count = 2 };
int own(int Count[Count]);
int own(int *);
int hidden(int Count, int values[Count]);
int hidden(int, int *);
int visible(int values[Count], int Count);
int visible(int *, int);

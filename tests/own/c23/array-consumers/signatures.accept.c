// N3096 6.7.6.3. The array bounds disappear but the element qualification remains.
typedef unsigned int Small[2];
typedef const unsigned int Large[5];
int read_value(const Small input);
int read_value(Large input);
int read_value(const unsigned int *input);

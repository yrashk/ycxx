// N3096 6.7.6.3. Equal size does not make signed and unsigned elements compatible.
typedef unsigned int Data[4];
int read_value(int *source);
int read_value(Data source); //! error:5

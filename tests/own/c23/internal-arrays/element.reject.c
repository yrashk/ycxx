// N3096 6.7. Signed and unsigned int remain different element types.
static unsigned int values[2];
extern int values[2]; //! error:12

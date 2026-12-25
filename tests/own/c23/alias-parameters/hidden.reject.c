// N3096 6.2.1p4,7. The first parameter hides the typedef in the second declaration.
typedef struct Device Port;
int inspect(int Port, Port *source); //! error:23

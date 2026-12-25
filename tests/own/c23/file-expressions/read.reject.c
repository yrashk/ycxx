// N3096 6.6 and 6.7.10. Reading a writable object requires a runtime value.
int input = 3;
int values[] = {1 + 2, input * 2}; //! error

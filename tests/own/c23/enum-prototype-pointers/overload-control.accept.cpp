// [dcl.enum] and [over.load]. C++ overloads distinguish both enums and the integer.
enum State { idle, running };
enum Light { dark, lit };
int select(State *);
long select(Light *);
short select(unsigned int *);

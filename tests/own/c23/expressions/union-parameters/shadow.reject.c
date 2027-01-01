// N3096 6.2.1 and 6.7.8. The preceding parameter hides the typedef name.
union Token { int value; };
typedef union Token Alias;
int hidden(int Alias, Alias item);
//! error@4:23

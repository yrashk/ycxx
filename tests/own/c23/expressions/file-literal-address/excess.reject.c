// N3096 6.7.10. A scalar literal admits just one explicit element.
// FLAGS: -pedantic-errors
int *bad = &(int){7, 11};
//! error@3:22

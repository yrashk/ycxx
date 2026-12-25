// N3096 6.2.7 and 6.7.6.2. An inferred array of two cannot be redeclared with three elements.
static int values[] = {1, 2};
extern int values[3]; //! error:12

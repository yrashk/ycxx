// N3096 6.2.1. The first parameter hides the alias in the second declaration.
typedef int Row[3];
int inspect(int Row, Row values); //! error:22

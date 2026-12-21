// N3096 6.7.8. A repeated typedef must agree on the number of rows.
typedef int Row[2];
typedef int Grid[3][2];
typedef Row Grid[4]; //! error:13

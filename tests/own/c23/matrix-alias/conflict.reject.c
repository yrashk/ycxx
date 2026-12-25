// N3096 6.7.8. A repeated typedef cannot change the inner dimension.
typedef int Grid[2][2];
typedef int Grid[2][3]; //! error:13

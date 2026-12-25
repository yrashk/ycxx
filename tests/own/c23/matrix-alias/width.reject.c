// N3096 6.7. The definition conflicts with the prior row width.
typedef int Grid[2][2];
extern int matrix[2][3];
Grid matrix; //! error:6

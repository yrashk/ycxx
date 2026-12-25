// N3220 6.7.1p4 and 6.7.7.4. The second type has an extra parameter.
typedef int Fold(int);
typedef int Fold(int, int); //! error:13

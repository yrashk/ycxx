// N3096 6.7.8. The second declaration changes the bound.
typedef int Row[2];
typedef int Pair[3];
typedef Row Pair; //! error:13

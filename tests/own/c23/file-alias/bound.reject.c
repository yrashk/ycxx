// N3096 6.2.7 and 6.7.6.2. The bounds differ even across an incomplete declaration.
typedef int Row[2];
Row values;
extern int values[];
extern int values[3]; //! error:12

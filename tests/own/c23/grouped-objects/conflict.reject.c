// N3096 6.7.6.2. The grouped name still denotes the same array.
extern int values[2];
extern int (values)[3]; //! error:13

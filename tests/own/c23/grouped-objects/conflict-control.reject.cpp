// [dcl.array]. Grouping cannot change a prior array bound.
extern int values[2];
extern int (values)[3]; //! error

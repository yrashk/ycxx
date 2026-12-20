// N3096 6.6 and 6.7.10. An ordinary variable is not an integer constant expression.
int row[3];
int index_value = 1;
int *selected = row + index_value; //! error

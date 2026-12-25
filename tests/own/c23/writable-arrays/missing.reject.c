// N3096 6.7.10p1. Only the final comma can lack a following initializer.
int values[4] = {-2, , 3}; //! error:22

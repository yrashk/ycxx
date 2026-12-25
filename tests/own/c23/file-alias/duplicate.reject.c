// N3096 6.9.2. Both declarations supply initializers.
typedef int Row[2];
Row values = {};
int values[2] = {1}; //! error:5

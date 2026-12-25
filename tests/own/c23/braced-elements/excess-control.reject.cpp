// [dcl.init.list]. A single integer cannot take two initializer values.
void check() {
    int values[2] = {{3, 5}}; //! error
}

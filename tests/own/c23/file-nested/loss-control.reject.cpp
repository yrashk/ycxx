// [conv.qual]. The address of a const pointer retains its qualification.
int *const fixed = nullptr;
int **p = &fixed; //! error

// N3096 6.7.10. A row cannot exceed the bound in the alias.
typedef int Grid[2][2];
Grid data = {{1, 2, 3}, {4}}; //! error

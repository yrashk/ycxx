// N3096 6.7. A later declaration conflicts with the completed type.
int grid[][2] = {{2}, {4}};
extern int grid[3][2]; //! error:12

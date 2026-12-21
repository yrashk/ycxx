// N3096 6.7. The inner bounds disagree in declarations of the same object.
static int grid[2][3];
extern int grid[2][4]; //! error

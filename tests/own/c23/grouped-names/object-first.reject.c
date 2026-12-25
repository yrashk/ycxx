// N3220 6.2.3p1 and 6.7.1p5. The ordinary identifier already denotes an object.
extern int status;
int (status)(void); //! error:6

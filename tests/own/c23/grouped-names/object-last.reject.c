// N3220 6.2.3p1 and 6.7.1p5. The grouped declarator introduced a function.
int (status)(void);
extern int status; //! error:12

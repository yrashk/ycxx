// N3096 6.7. The declared pointer types have different row widths.
extern int (*p)[2];
int (*p)[3]; //! error:7

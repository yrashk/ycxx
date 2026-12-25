// N3096 6.2.1. A later declaration does not make this name visible.
int *p = &later; //! error:11
extern int later;

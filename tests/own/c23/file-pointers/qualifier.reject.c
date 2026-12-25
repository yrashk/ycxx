// N3096 6.7.3. Both declarations must agree on top-level const.
int *const p;
extern int *p; //! error

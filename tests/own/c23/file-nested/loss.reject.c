// N3096 6.7.10. The address of a const pointer cannot initialize a writable slot view.
int *const fixed = nullptr;
int **p = &fixed; //! error

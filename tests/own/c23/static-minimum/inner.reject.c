// N3096 6.7.6.2. Only the outermost array derivation can specify a minimum.
int inspect(int a[2][static 3]); //! error

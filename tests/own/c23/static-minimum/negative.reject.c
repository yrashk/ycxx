// N3096 6.7.6.2. A negative constant expression cannot set the minimum.
int inspect(int a[static -2]); //! error

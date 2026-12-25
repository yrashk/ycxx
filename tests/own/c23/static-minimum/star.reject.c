// N3096 6.7.6.2. An unspecified size cannot provide a minimum.
int inspect(int a[static *]); //! error

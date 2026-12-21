// N3096 6.7.6.2. The grammar allows only one static in the brackets.
int inspect(int a[static static 2]); //! error:26

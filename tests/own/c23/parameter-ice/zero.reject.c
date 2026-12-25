// N3096 6.7.6.2. The parameter hides the typedef, so the bound is zero on native targets.
typedef char T;
int inspect(int T, int values[sizeof(T) != sizeof(int)]); //! error

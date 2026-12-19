// N3096 6.7.3p10 and 6.7.6.3. Adjusting to a pointer preserves element const.
typedef int Row[3];
int read_value(const Row source);
int read_value(int *source); //! error:5

// N3220 6.7.7.3. A constant zero remains invalid before adjustment.
// FLAGS: -pedantic-errors
enum { Width = 2 };
int scan(int values[Width - 2]); //! error

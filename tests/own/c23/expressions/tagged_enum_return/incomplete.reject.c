// N3096 6.7.2.3p2. The enum tag must be complete where it is used.
// FLAGS: -pedantic-errors
enum Missing early(void); //! error:6
enum Missing { Later = 1 };

// N3096 6.7p4. Inline does not change function type compatibility.
static inline int read_value(int);
static int read_value(unsigned int); //! error:12

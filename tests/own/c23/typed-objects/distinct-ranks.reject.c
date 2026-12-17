// N3096 6.2.5 and 6.7p4. Equal storage sizes do not make these types compatible.
long offset;
extern long long offset; //! error

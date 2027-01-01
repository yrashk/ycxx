// N3096 6.2.7 and 6.7.6.3. The two tags remain distinct despite matching bases.
enum Line : short { North };
enum Row : short { South };
int index_of(enum Line);
int index_of(enum Row); //! error:5

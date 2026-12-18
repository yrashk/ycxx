// N3096 6.2.5p20 and 6.7p4. Plain and signed char are distinct even with the same range.
extern char symbol;
signed char symbol; //! error

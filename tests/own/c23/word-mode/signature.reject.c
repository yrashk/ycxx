// GNU word mode and N3096 6.7.6.3p14. The parameter type changes.
typedef unsigned int Index __attribute__((mode(word)));
int seek(Index position);
int seek(unsigned int); //! error:5

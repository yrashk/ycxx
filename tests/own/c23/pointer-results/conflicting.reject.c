// N3096 §§6.7p4, 6.7.6.3p14. Pointee qualification affects compatibility.
typedef const char *Text;
Text title(int);
char *title(int); //! error@4:7

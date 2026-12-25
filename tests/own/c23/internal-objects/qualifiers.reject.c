// N3096 §§6.7p4, 6.7.3p11. Redeclarations must agree on qualification.
static const int limit = 10;
extern int limit; //! error@3:12

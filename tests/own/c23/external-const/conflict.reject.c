// N3096 6.7. Declarations in the same scope must agree on qualification.
extern const int items[2];
int items[2]; //! error:5

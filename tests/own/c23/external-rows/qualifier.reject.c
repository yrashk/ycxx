// N3096 6.7. Element qualification must agree across declarations.
extern const int data[2][3];
int data[2][3]; //! error:5

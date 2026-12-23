// N3096 6.2.1p7. The enumerator is not visible at the member declaration.
struct Row { int data[Width]; }; //! error:23
enum { Width = 3 };

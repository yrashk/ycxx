// #307, CWG2229: an unnamed bit-field cannot be cv-qualified ([class.bit]/2).
// XFAIL: gcc GCC 16 accepts a cv-qualified unnamed bit-field
struct S { const int : 3; }; //! error

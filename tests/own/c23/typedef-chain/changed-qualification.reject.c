// N3220 6.7.1p4. The second declaration drops the inherited qualifier.
typedef const int Fixed;
typedef Fixed Reading;
typedef int Reading; //! error

// XFAIL: clang Clang accepts two distinct enum formals after an unsigned declaration (#3852).
typedef enum { first_idle, first_active } First;
typedef First FirstAlias;
typedef enum { other_idle, other_active } Other;
int inspect(unsigned int);
int inspect(First);
int inspect(Other);  //! error:5

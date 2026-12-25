// N3096 6.5.4p1. A cast requires an operand after the closing parenthesis.
typedef unsigned int Count;
enum { Limit = (Count) }; //! error:24

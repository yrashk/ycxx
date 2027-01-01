// N3096 6.3.2.3p3, 6.6 and 6.7.10. Parentheses preserve a zero-valued integer constant expression.
// PEER: enum-observer.c
// EXIT: 0
typedef int (*Action)(int);
int adjust(int);
enum Value { Zero = 0 };

Action plain = Zero;
Action grouped = (Zero);
Action table[3] = { Zero, adjust, (Zero) };

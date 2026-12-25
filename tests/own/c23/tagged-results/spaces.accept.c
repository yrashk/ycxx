// N3220 6.2.3p1 and 6.7.7.2p2. The tag and ordinary identifier name different types.
typedef int Code;
struct Code;
typedef volatile struct Code *Result;
Result fetch(Code value);
volatile struct Code *fetch(int);

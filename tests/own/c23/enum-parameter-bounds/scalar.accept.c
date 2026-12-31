// N3220 6.6, 6.7.3.3 and 6.7.7.3–4. Each fixed bound adjusts away.
enum { Rows = 2 };
enum Padding : unsigned short { Extra = 1 };
int scan(const int input[Rows]);
int scan(const int [Extra + Rows]);
int scan(const int *);

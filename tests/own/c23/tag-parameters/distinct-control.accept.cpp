// [over.load]. Distinct pointer parameter types allow two overloads.
struct Width { int value; };
struct Height { int value; };
int measure(struct Width *);
int measure(struct Height *);

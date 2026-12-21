// N3220 6.2.3p1. A tag, a typedef and members of different structures can share a name.
typedef int Index;
struct Index { int Index; };
struct Table { long Index; };

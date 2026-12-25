// N3096 6.2.3p1 and 6.7.2.3p11. The tags share spellings with ordinary identifiers.
typedef int Index;
struct Index;
struct Count;
typedef long Count;
struct Index { int Index; };
struct Count { long Count; };

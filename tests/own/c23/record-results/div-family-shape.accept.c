// WG14 N3096 6.7.6.3p1, p14; ISO C declarations only.
typedef struct { int whole; int residue; } IntDivision;
typedef struct { long whole; long residue; } LongDivision;
typedef struct { long long whole; long long residue; } WidestDivision;

extern IntDivision divide_int(int numerator, int denominator);
extern LongDivision divide_long(long numerator, long denominator);
extern WidestDivision divide_widest(long long numerator, long long denominator);

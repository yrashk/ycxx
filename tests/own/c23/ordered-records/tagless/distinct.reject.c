// N3096 6.7 and 6.7.2.3. Two tagless definitions in one unit denote distinct types.
typedef struct { int value; int limit; } Reading;
typedef struct { int value; int limit; } Measurement;
int update(Reading *, int);
int update(Measurement *, int);
//! error@5:5

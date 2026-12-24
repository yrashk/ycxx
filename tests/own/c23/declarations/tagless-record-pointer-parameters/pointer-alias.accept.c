// N3220 6.7.7.2, 6.7.7.4p14 and 6.7.9p3. Only the pointer's own qualifiers are discarded.
typedef struct { int count; } Counter;
typedef Counter Meter;
typedef const Counter *View;
int inspect(View);
int inspect(const Meter *restrict input);
int inspect(Counter const *const);

// N3096 6.2.3p1. The tag, member and enum typedef inhabit separate name spaces.
struct Mode;
typedef enum { Slow, Fast } Mode;
struct Mode { int Mode; };
typedef Mode Speed;
static_assert(Fast == 1);

typedef struct { int generation; } HatchNode;
typedef HatchNode HatchAlias;

extern int place_hatch(HatchNode const *volatile *const slot);
extern int place_hatch(const HatchAlias *volatile *volatile slot);
extern int place_hatch(HatchAlias const *volatile *slot);

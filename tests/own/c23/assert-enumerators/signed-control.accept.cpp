// [dcl.enum], [conv.prom] and [dcl.pre]. The unscoped enumerator promotes to int.
enum { Step = 11U };
static_assert(Step - 12 < 0, "signed subtraction");

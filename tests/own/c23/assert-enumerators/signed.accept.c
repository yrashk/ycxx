// N3096 6.7.2.2p11,14 and 6.7.11. The representable enumerator has type int.
enum { Step = 11U };
static_assert(Step - 12 < 0, "signed subtraction");
static_assert(Step == 11);

// N3096 6.2.1p7 and 6.7.2.2p11,14. Step already has type int at the next initializer.
enum { Step = 11U, Delta = (Step) - 12, Zero, Unit };
enum { Extent = (Step) * (Unit + 2), Next };
static_assert(Delta == -1 && Zero == 0 && Unit == 1);
static_assert(Extent == 33 && Next == 34);

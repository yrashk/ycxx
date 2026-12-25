// N3096 6.2.1p7 and 6.7.2.2p11,14. Narrow enough enumerators have type int.
typedef unsigned int Word;
typedef enum { Step = (Word)11, Span = Step * 2, Next } Size;
typedef enum { Offset = Step - 12, Remaining = (Next) - Span } Position;
static_assert(Step - 12 < 0 && Span == 22 && Next == 23);
static_assert(Offset == -1 && Remaining == 1);

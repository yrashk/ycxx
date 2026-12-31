// N3220 6.5.2.1, 6.5.3.4 and 6.5.4.2. No object is needed to determine these types.
enum Mode { First = 1, Last = 8 };
struct Entry { char prefix[1]; enum Mode mode; const enum Mode frozen; volatile enum Mode live; unsigned long tail; };
_Static_assert(_Generic(&((struct Entry *)0)->mode, enum Mode *:1, default:0), "nominal");
_Static_assert(_Generic(&((struct Entry *)0)->frozen, const enum Mode *:1, default:0), "const");
_Static_assert(_Generic(&((struct Entry *)0)->live, volatile enum Mode *:1, default:0), "volatile");
_Static_assert(_Generic(&((struct Entry *)0)->mode, unsigned int *:1, default:0), "compatible");

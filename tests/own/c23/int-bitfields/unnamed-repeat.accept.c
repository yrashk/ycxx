// N3220 6.2.7 and 6.7.3.4. Both unnamed widths agree after expansion.
#define GAP 0x3U
struct Mark { char first; unsigned : GAP; unsigned : 0; char last; };
struct Mark { char first; unsigned : 3; unsigned : 0; char last; };

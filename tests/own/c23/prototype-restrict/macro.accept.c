// N3220 6.10.5 and 6.7.7.4p14. The outer pointer qualifier comes from a GNU spelling.
#define SEPARATE __restrict
struct Clock;
extern int format(char *SEPARATE text, const struct Clock *SEPARATE source);
extern int format(char *, const struct Clock *);

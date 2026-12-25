// N3220 6.10.5 and 6.7.7.4p14. The GNU suffix does not change the return type.
struct Token { int kind; };
#define RESULT const struct Token *
#define ATTR __attribute__((__nothrow__, __nonnull__(1)))
extern RESULT parse(const char *text) ATTR;
const struct Token *parse(const char *);

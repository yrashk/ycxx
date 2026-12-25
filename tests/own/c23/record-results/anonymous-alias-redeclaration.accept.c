// WG14 N3096 6.7p4 and 6.7.6.3p14.
typedef struct { int first; int second; } Span;
typedef Span SpanAlias;

extern Span capture(void);
extern SpanAlias capture(void);

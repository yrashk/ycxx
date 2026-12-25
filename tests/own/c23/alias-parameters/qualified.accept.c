// N3220 6.7.7.2p1-2 and 6.7.7.4p14. Only the outer pointer loses its qualifiers.
typedef struct Device { int state; } Port;
typedef const volatile struct Device *View;
int inspect(View);
int inspect(const Port volatile *const restrict volatile source);
int inspect(volatile const struct Device *);

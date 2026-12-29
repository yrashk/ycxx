// N3220 6.7.7.4 and 6.7.9. Ignore the top-level qualifiers when comparing function types.
typedef struct Event { int code; } Packet;
extern int submit(Packet item);
extern int submit(volatile struct Event);
extern int submit(const struct Event event);

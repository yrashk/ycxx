// N3220 6.7.3.4, 6.7.7.4 and 6.7.9. Completion preserves the parameter's identity.
struct Event;
extern int submit(struct Event);
typedef struct Event Packet;
struct Event { int code; };
extern int submit(const Packet item);

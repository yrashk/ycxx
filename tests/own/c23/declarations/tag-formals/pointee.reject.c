// N3220 6.7.7.4. The second parameter retains its pointed-to qualifier.
typedef struct Event { int code; } Packet;
extern int receive(struct Event, const struct Event *);
extern int receive(const Packet, struct Event *); //! error:12

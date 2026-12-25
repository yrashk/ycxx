// N3220 6.2.7 and 6.7.7.4. Identical fields do not make two tags compatible.
struct Event { int code; };
typedef struct Other { int code; } Packet;
extern int submit(Packet);
extern int submit(struct Event); //! error:12

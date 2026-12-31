struct Opaque;
struct Packet { int serial; };
typedef struct Packet Packet;
struct Envelope {
    int tag;
    struct Opaque *context;
};

void touch(Packet *);
unsigned int code(Packet *);
unsigned long extent(const Packet *);
int *successor(Packet *);

void update(struct Envelope *);
unsigned long widen(struct Envelope *);
unsigned long measure(struct Envelope *);
int *next_packet(struct Envelope *);

struct Packet { int head; int buf[3]; int end; };
struct Group { unsigned char bytes[4]; int code; };

extern struct Packet partial;
extern struct Packet onward;
extern struct Packet flat;
extern struct Packet replaced;
extern struct Packet patched;
extern struct Group packed;

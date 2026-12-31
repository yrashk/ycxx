struct Packet { int id; unsigned char tag; unsigned char data[]; };
int copy_packet(struct Packet *dst, const struct Packet *src);

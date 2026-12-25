struct Buffer {
    unsigned char bytes[5];
    int stamp;
};
struct Packet {
    int before;
    struct Buffer buffer;
    int slots[3];
    int after;
};
int inspect(struct Packet *p, int mode);
int exercise(void);

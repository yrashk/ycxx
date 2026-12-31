struct Packet {
    unsigned char kind;
    unsigned long count;
    unsigned short code;
};
typedef struct Packet Packet;
struct Label { int number; };

unsigned long packet_size(void);
unsigned long label_size(void);
void measure(void);
void observe(unsigned long);

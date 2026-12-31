struct Token {
    unsigned int tag : 7;
    signed int shift : 13;
    unsigned int index : 12;
};

struct Packet {
    int stamp;
    unsigned int series : 17;
    signed int offset : 21;
    unsigned int check : 9;
};

struct Token echo_token(struct Token value);
struct Packet echo_packet(struct Packet value);
int read_token(struct Token value);
int read_packet(struct Packet value);
int forward_values(struct Token token, struct Packet packet);
int observe(struct Token token, struct Packet packet);

struct Slice {
    int base;
    unsigned char flags;
    int count;
};

struct Packet {
    int prefix;
    struct Slice part;
    int suffix;
};

int inspect(struct Packet *packet);
int cross(int n);
int patch(int n);
int replace(int n);

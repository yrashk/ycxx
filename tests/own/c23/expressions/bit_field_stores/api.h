struct Sample {
    unsigned int lead : 3;
    unsigned int bits : 10;
    signed int delta : 10;
    unsigned int tail : 5;
    unsigned int whole : 32;
    int mirror;
};

void write_pair(struct Sample *p, int n, int d);
void chain_bits(struct Sample *p, int n);
void chain_delta(struct Sample *p, int n);
int set_bits(struct Sample *p, int n);
int set_delta(struct Sample *p, int n);
unsigned int set_whole(struct Sample *p, unsigned int n);
int compare_bits(struct Sample *p, int n);
int compare_whole(struct Sample *p, int n);

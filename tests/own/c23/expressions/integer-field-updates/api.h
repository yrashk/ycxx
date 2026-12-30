struct Counters {
    unsigned int type;
    unsigned char byte;
    unsigned char guard;
    unsigned short small;
    short delta;
    unsigned long wide;
};

int advance(struct Counters *p);
int local(void);

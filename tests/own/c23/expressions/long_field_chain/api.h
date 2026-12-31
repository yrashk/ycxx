struct Ledger {
    int before;
    unsigned first;
    unsigned char byte;
    unsigned short half;
    unsigned word;
    unsigned long wide;
    int after;
};

int fill(struct Ledger *p, unsigned long input);
int clear_fields(struct Ledger *p);

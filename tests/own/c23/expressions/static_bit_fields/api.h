struct Stamp {
    unsigned int kind : 5;
    signed int delta : 11;
    unsigned int : 3;
    unsigned int zone : 8;
    int serial;
};

int inspect_stamps(struct Stamp *rows);
int expose_stamps(void);

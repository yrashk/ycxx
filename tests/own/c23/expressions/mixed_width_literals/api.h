struct Meter {
    unsigned char tag;
    long total;
    bool active;
    short delta;
    unsigned short units;
    char letter;
};

int compare_meters(struct Meter *local, struct Meter *literal);
int sample(int n);
int promoted_delta(int n);
int promoted_tag(int n);
int truth(int n);

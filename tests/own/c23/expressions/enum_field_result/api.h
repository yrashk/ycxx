enum State { Broken = -19, Idle = 0, Ready = 37 };

struct Channel {
    int tag;
    enum State status;
    int guard;
};

int fail_channel(struct Channel *);
int open_channel(struct Channel *);
int adjusted_status(struct Channel *, int);
int choose_status(struct Channel *, int);

struct Ticket {
    int code;
    int guard;
};

void stamp(void *);
int inspect(const void *, int, int);
int submit(int);

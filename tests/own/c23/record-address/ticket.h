struct Ticket {
    int code;
    unsigned long stamp;
};

int inspect(struct Ticket *, struct Ticket *, const struct Ticket *, const struct Ticket *);

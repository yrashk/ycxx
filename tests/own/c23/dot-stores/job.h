struct Job {
    int id;
    struct Job *prev;
    const struct Job *next;
    unsigned int flags;
    unsigned long serial;
};

int observe(struct Job *, const struct Job *);

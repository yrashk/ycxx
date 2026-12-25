struct Job {
    int id;
    struct Job *prev;
};

int inspect(struct Job *, struct Job *, struct Job *, struct Job *);

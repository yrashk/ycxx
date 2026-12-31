struct Slots {
    int guard;
    void *target;
    const void *source;
};

void assign_slots(struct Slots *, void *, const void *);
void share(struct Slots *, void *);
void bind_ints(struct Slots *, int *, const int *);
void reset_slots(struct Slots *);

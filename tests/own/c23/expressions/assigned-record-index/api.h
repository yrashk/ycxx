struct Sample {
    int tag;
    int bucket;
};

struct Sample *select_samples(int, struct Sample *);
void count_pair(struct Sample *, int *, int);
void count_run(struct Sample *, int *);
void repeat_run(struct Sample *, int *, int);

struct Link { int tag; struct Link *next; int *value; int tail; };
int inspect(struct Link *link);
int connect(struct Link *prior, int *data);
int clear(struct Link *prior);

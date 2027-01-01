struct Action { int tag; int (*step)(int); int bias; };

int advance(int);
int retreat(int);
int inspect(struct Action *, struct Action *, struct Action *, struct Action *, struct Action *);
int submit(int);

struct Node { int *data; struct Node *next; const int *view; int count; };
int inspect(struct Node *node);
int build(int *data, struct Node *next);
int partial(int *data);

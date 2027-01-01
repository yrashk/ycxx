struct Node { struct Node *next; int key; };
struct Left;
struct Right;
struct Left { struct Right *peer; int number; };
struct Right { struct Left *owner; int weight; };

int self_link(struct Node *source, int n);
int mutual_link(struct Left *source, int n);

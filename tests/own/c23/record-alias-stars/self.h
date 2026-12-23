typedef struct Node Node;
typedef Node Link;
struct Node {
    unsigned char tag;
    const Link *const *volatile previous;
    int count;
};

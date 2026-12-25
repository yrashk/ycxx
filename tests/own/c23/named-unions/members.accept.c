// N3220 6.2.3p1, 6.7.3.2p11 and 6.7.9p3. Each member has a complete object type.
typedef int (*Callback)(int);
typedef long Number;
union Value;
typedef union Value {
    struct Node *node;
    void *address;
    unsigned char byte;
    Number count;
    double ratio;
    Callback apply;
} Value;

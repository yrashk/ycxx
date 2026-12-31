struct Setting { int tag; int value; };
struct Panel {
    int before;
    struct Setting inner;
    int after;
};
typedef struct Panel Panel;
struct Opaque;
struct Handle { struct Opaque *data; };

int read_value(const struct Panel *);
int active(struct Handle *);

// [conv.ptr] and [expr.ass]. Matching layouts cannot convert unrelated class pointers.
typedef struct Page { int id; } Page;
struct Book { int id; };
struct Cache { Page *entry; };
void change(struct Cache *p, struct Book *other) {
    p->entry = other; //! error
}

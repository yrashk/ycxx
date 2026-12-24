// [expr.call] and [conv.qual]. Passing the field would discard pointee const.
struct Record { const void *context; };
int change(void *);
int apply(Record *p) {
    return change(p->context); //! error
}

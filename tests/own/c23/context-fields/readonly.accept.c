// N3220 6.3.2.1 and 6.5.3.3–4. Conversion retains the context's pointee qualifier.
typedef int (*Inspect)(const void *);
struct Record {
    Inspect inspect;
    const void *context;
};

int observe(const void *);

int indirect(const struct Record *p) {
    return p->inspect(p->context);
}

int direct(const struct Record *p) {
    return observe(p->context);
}

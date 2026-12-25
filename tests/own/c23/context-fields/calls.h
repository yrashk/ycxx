typedef int (*VisitFn)(void *, int, const void *);

typedef struct VisitRecord {
    int marker;
    VisitFn visit;
    void *context;
    void *const alternate;
} VisitRecord;

int observe_direct(void *, int, const void *);

int invoke_member_arguments(const VisitRecord *table, int code)
{
    return table->visit(table->context, code, table->alternate);
}

int forward_member_arguments(const VisitRecord *table, int code)
{
    return observe_direct(table->alternate, code, table->context);
}

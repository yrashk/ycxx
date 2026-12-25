// [dcl.fct] and [dcl.typedef]. C linkage precludes an overload on the visitor type.
extern "C" {
    struct Database;
    typedef int (*Visitor)(void *, int, char **, char **);
    int execute(struct Database *db, const char *query,
                int (*visit)(void *context, int count, char **values, char **names),
                void *context, char **error);
    int execute(struct Database *, const char *, Visitor, void *, char **);
}

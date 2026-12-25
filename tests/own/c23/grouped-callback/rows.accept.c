// N3220 6.7.7.1, 6.7.7.2 and 6.7.7.4p14. Each spelling takes the same row visitor.
struct Database;
typedef int (*Visitor)(void *, int, char **, char **);
int execute(struct Database *db, const char *query,
            int (*visit)(void *context, int count, char **values, char **names),
            void *context, char **error);
int execute(struct Database *, const char *, Visitor, void *, char **);

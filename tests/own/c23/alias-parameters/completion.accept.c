// N3220 6.7.3.4p4-5, 6.7.7.4p14 and 6.7.9p3. Completion preserves the parameter type.
typedef struct Connection Database;
typedef struct Connection *Handle;
int close_db(Database *db);
int close_db(Handle);
struct Connection { int id; };
int close_db(struct Connection *);
int close_db(Database *);

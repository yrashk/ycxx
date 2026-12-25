struct Node { int id; };
typedef struct Node Entry;
typedef struct Opaque Opaque;

int install(struct Node **link, Entry *item);
int publish(const Entry **link, Entry *item);
int defer(Opaque **link, Opaque *item);
int clear_entry(Entry **link);
int clear_pending(Opaque **link);

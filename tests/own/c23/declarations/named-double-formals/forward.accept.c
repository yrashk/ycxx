// N3220 6.7.7.2, 6.7.7.4 and 6.7.9. Only the outermost pointer loses its qualification.
struct Record;
typedef struct Record Row;
typedef const Row *ReadOnly;
int lookup(const struct Record *volatile *const slot);
int lookup(ReadOnly volatile *slot);
int lookup(Row const *volatile *slot);

// N3096 6.2.7 and 6.7p4. Object declarations must agree on the nominal referent.
typedef struct Reader Source;
struct Writer;
extern Source *current;
extern struct Writer *current; //! error:23

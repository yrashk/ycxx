// N3096 6.2.2 and 6.7p4. An external object and a function cannot share this identifier.
struct Entry;
extern struct Entry *lookup(void);
extern struct Entry *lookup; //! error:22

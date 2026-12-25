// N3096 6.2.3 and 6.7p3. The alias already occupies this ordinary identifier.
typedef struct Entry Record;
extern struct Entry *Record; //! error:22

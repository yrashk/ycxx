// N3096 6.7.6.3p14 and 6.7.8p3. A by-value parameter differs from a pointer.
typedef struct Note Note;
typedef int Report(Note);
typedef int Report(struct Note *); //! error:13

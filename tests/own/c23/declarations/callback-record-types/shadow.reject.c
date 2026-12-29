// N3096 6.2.1p4,7. The earlier parameter hides the typedef in this prototype.
typedef struct Note Note;
typedef int (*Report)(int Note, Note value); //! error:33

// N3220 6.7.7.2, 6.7.7.4 and 6.7.9. Preserve referent qualifiers through aliases.
typedef enum { ok, truncated, corrupt } Status;
typedef Status Outcome;
typedef const volatile Outcome Report;
typedef int Answer;
typedef unsigned long Count;
typedef unsigned int Flags;
Answer validate(const void *bytes, Count size, Flags flags, Status *result);
int validate(const void *, unsigned long, unsigned int, Outcome *const);
int inspect(Report *volatile item);
int inspect(const volatile Status *);

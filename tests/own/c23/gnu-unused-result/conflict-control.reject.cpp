// [over.load]. The GNU attribute does not allow overloads distinguished only by result.
int measure(int);
long measure(int) __attribute__((warn_unused_result)); //! error:6

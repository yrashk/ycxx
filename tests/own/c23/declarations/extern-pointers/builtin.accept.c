// N3096 6.7.6.1 and 6.7.8. Qualifiers on the builtin alias apply to the pointee.
typedef unsigned long Counter;
extern const volatile Counter *total;
extern volatile const unsigned long *total;
extern const void *context;

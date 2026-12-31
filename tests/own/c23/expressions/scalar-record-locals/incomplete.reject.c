// N3096 6.7 and 6.7.8. A forward declaration cannot provide storage size.
typedef struct Pending Pending;
void *bad(void *context) {
    Pending local; //! error:13
    return context;
}

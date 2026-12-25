// N3096 6.2.3. Both declarators introduce names in the same member namespace.
struct Handler {
    int (*run)(int);
    int (*run)(long); //! error:11
};

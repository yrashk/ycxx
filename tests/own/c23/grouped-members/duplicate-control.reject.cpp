// [class.mem.general]. Member objects cannot overload by callback type.
struct Handler {
    int (*run)(int);
    int (*run)(long); //! error
};

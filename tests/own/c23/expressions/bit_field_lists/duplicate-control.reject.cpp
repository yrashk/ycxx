// [class.mem.general]. An unnamed separator does not start a new member scope.
struct Node {
    int link : 7, : 0,
        *link; //! error
};

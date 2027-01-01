// [class.mem.general]. C++ requires the array field to have a complete type.
// FLAGS: -pedantic-errors
struct Row {
    int count;
    int a[]; //! error
};

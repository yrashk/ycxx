typedef const char *Label;
typedef int (*Action)(int);
struct Directory {
    int index;
    Label const left, right;
    Action volatile start, stop;
    int count;
};

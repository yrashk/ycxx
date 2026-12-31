typedef enum { Refused = -17, Installed = 29 } Result;
typedef int (*Hook)(const void *, int, void *);
struct Filter {
    int before;
    Hook action;
    int after;
};

Result install(struct Filter *, Hook);

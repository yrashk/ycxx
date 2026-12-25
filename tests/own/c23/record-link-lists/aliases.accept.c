// N3220 6.7.7.2 and 6.7.9. Each declarator starts from the same qualified synonym.
typedef struct Task Task;
typedef const Task View;
struct Task {
    View *const *volatile owner, *first, **last;
};

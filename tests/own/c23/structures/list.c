// WG14 N3096 6.7.2.1, 6.5.2.3. Each job owns its links.
#include "config.h"

struct Job {
    int id;
    struct Job *prev;
    struct Job *next;
};

static void insert_after(struct Job *at, struct Job *job) {
    job->next = at->next;
    job->prev = at;
    at->next->prev = job;
    at->next = job;
}

static void detach(struct Job *job) {
    job->prev->next = job->next;
    job->next->prev = job->prev;
    job->prev = job;
    job->next = job;
}

int main(void) {
    struct Job root;
    root.prev = &root;
    root.next = &root;
    struct Job a, b, c;
    a.id = 3;
    b.id = 5;
    c.id = 9;
    insert_after(&root, &a);
    if (root.prev != &a || a.next != &root)
        return 101;
    insert_after(&a, &c);
    insert_after(&a, &b);
    if (a.next != &b || c.prev != &b)
        return 102;
    detach(&b);
    if (a.next != &c || c.prev != &a || b.next != &b)
        return 103;
    insert_after(&root, &b);
    int order = 0;
    struct Job *p = root.prev;
    for (int i = 0; i < 3; ++i) {
        if (p == &root || p->prev->next != p)
            return 104;
        order = 10 * order + p->id;
        p = p->prev;
    }
    if (order != 935 || p != &root)
        return 105;
    detach(&a);
    detach(&c);
    detach(&b);
    if (root.prev != &root || root.next != &root)
        return 106;
    return BONUS;
}

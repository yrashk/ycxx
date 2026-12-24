// [dcl.link]/5. Methods keep C++ function types while callback parameters use C linkage.
extern "C" {
    typedef int (*Task)(int);
    struct Queue {
        int size() const;
        int submit(int (*callback)(int));
        static int apply(int (*callback)(int));
    };
}

int Queue::size() const { return 1; }
int Queue::submit(Task callback) { return callback(3); }
int Queue::apply(Task callback) { return callback(5); }
static_assert(__is_same(decltype(&Queue::apply), int (*)(Task)));

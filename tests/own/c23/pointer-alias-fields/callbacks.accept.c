// N3220 6.7.7.2p1 and 6.7.9p3. The chain names a pointer to a function.
typedef void (*Listener)(int);
typedef Listener Action;
typedef struct Hooks {
    Action notify;
    Action backup[2];
} Hooks;

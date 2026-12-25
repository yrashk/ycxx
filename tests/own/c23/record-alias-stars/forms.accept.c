// N3096 6.7.6.1 and 6.7.8. All three members point at the same incomplete record.
typedef struct Port Port;
typedef Port Socket;
typedef struct Port *Handle;
struct Router {
    Socket *primary;
    struct Port *secondary;
    Handle spare;
};

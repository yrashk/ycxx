// N3220 6.7.3.2p3 and 6.7.7.2p1. The referenced structure can remain incomplete.
struct Port;
typedef struct Port *Link;
struct Bus {
    Link active;
    Link ports[4];
};

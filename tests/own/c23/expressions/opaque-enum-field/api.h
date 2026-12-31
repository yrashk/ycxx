struct Hidden;
enum Phase { Lost = -11, Waiting = 0, Ready = 23 };
struct Channel {
    int prefix;
    enum Phase phase;
    int suffix;
};
typedef struct Channel Channel;

struct Handle {
    int number;
    struct Hidden *link;
};

int is_ready(struct Handle *);
int still_live(struct Handle *);

struct endpoint {
    int *link;
    unsigned int token;
    unsigned int state;
};

struct routes {
    unsigned int count;
    struct endpoint entries[3];
    int *fallback;
};

static int gate;
static struct routes routing = {
    .entries[1].token = 7U,
    11U,
    .entries[0] = { .token = 3U, .link = &gate },
    .count = 2U,
};

int main(void) {
    if (routing.count != 2U || routing.fallback != 0)
        return 1;
    if (routing.entries[0].link != &gate || routing.entries[0].token != 3U || routing.entries[0].state != 0U)
        return 2;
    if (routing.entries[1].link != 0 || routing.entries[1].token != 7U || routing.entries[1].state != 11U)
        return 3;
    if (routing.entries[2].link != 0 || routing.entries[2].token != 0U || routing.entries[2].state != 0U)
        return 4;

    *routing.entries[0].link = 19;
    return gate != 19;
}

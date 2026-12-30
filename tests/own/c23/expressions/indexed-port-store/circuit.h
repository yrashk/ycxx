struct Contact {
    int *line;
    int code;
};

struct Circuit {
    struct Contact contacts[2];
};

extern struct Circuit circuit;

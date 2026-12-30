struct Frozen {
    int prefix;
    const int values[3];
    int suffix;
};

int omitted(int x);
int spelled(int x);
int reversed(int x, int y);
int inspect(const struct Frozen *r);

struct Pair { int first; int second; };
int difference(int x, int y);

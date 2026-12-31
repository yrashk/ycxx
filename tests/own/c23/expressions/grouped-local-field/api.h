struct Badge {
    int serial;
    unsigned int flags;
};
typedef struct Badge Badge;

int check_local(int);
void inspect(const struct Badge *, int);

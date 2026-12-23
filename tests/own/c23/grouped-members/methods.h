typedef struct Channel Channel;
struct Methods {
    int (*close)(Channel *);
    int (*read)(Channel *channel, void *buffer, int count, long long offset);
};
typedef int (*Close)(Channel *);
typedef int (*Read)(struct Channel *, void *, int, long long);
struct Aliased {
    Close close;
    Read read;
};

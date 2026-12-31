struct Parcel { int code; };

struct Parcel *fetch(int index);
void release(void *item);
void inspect(const void *item);
void send(int index);
void preview(int index);

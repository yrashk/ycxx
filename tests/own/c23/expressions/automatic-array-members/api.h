struct Batch { int first; int values[4]; int last; };
struct Frame { unsigned char bytes[4]; int kind; };
int triple(int value);
int inspect_batch(struct Batch *p);
int inspect_frame(struct Frame *p);
int batch(int n);
int frame(int n);

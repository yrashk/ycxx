struct Reading {
    int channel;
    int value;
};
typedef struct Reading Reading;
typedef Reading Sample;

int via_alias(int);
int via_tag(int);
int scoped(int);
void publish(int);
void inspect(struct Reading *, Reading *);

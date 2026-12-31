struct Reading { int channel; int value; };
typedef struct Reading Sample;
typedef Sample Measurement;
typedef struct { int channel; int value; } Limit;
typedef Limit Threshold;

int inspect(struct Reading *sample, Limit *limit);
int submit_samples(int n);
int tagged(int n);
int tagless(int n);

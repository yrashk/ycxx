typedef struct { int magnitude; } Sample;
typedef Sample StoredSample;
typedef struct WaitingSample WaitingSample;

int keep_reading(int input)
{
    const StoredSample *volatile observer;
    Sample *pending;
    WaitingSample *future;
    int reading = input;
    return reading;
}

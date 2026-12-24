typedef struct { int value; } DriftSample;

extern int read_drift(const DriftSample **slot);
extern int read_drift(DriftSample **slot); //! error:12

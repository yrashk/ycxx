typedef enum { Frozen = -23, Idle = 0, Running = 17 } Phase;
typedef Phase Stage;

Phase sample_phase(int);
Stage sample_phase(int);
int capture(int);
int compare_samples(int, int);

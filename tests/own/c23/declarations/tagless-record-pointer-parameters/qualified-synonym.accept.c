typedef struct { int epoch; unsigned int levels; } TelemetryFrame;
typedef TelemetryFrame SignalFrame;

int inspect_signal(const volatile SignalFrame *const candidate);
int inspect_signal(TelemetryFrame volatile const *candidate);

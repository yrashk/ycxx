typedef enum { measurement_low = -9, measurement_high = 2 } Measurement;
typedef enum { status_fresh = 3, status_saved = 13 } Snapshot;
typedef Measurement RecordedMeasurement;
typedef Snapshot SnapshotMode;
extern int record_snapshot(unsigned int mode);
extern RecordedMeasurement record_snapshot(SnapshotMode mode);

// N3220 6.7.7.4p14 and 6.7.9p3. A top-level qualifier drops from the adjusted formal.
typedef enum { Stopped = -1, Started = 1 } State;
typedef State StateAlias;
int update(int key, const StateAlias value);
int update(int, State);
int update(int, int);

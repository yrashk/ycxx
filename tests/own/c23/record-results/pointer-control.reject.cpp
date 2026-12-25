// [over.load]. The pointer result cannot distinguish an overload.
typedef struct Event Entry;
Entry *next_event(void);
Entry next_event(void); //! error:7

// N3220 6.7.1p5 and 6.7.7.4p14. Completing the tag cannot change the result to a pointer.
typedef struct Event Entry;
Entry next_event(void);
struct Event { int code; };
Entry *next_event(void); //! error:8

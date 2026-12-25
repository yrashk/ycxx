// N3220 6.7.1p5 and 6.7.7.4p14. A record and a pointer to it are different results.
typedef struct Event Entry;
Entry *next_event(void);
Entry next_event(void); //! error:7

// N3096 6.2.3 and 6.7. An existing object blocks publication of a synonym.
int current;
typedef struct Cache Store;
typedef Store State;
typedef State current; //! error:15

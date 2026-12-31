// N3096 6.2.3 and 6.7. A later object conflicts with the ordinary synonym.
typedef struct Cache Store;
typedef Store State;
typedef State Current;
int Current; //! error:5

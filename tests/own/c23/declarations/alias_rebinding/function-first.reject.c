// N3096 6.2.3 and 6.7. A bare record synonym cannot replace a function.
int refresh(void);
typedef struct Cache Store;
typedef Store State;
typedef State refresh; //! error:15

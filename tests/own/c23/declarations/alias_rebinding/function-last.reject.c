// N3096 6.2.3 and 6.7. A function cannot displace the last alias in the chain.
typedef struct Cache Store;
typedef Store State;
typedef State Refresh;
int Refresh(void); //! error:5

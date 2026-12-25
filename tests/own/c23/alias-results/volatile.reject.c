// N3220 6.7.7.2p2 and 6.7.7.4p14. The new result adds pointee volatile.
typedef struct Page Sheet;
typedef struct Page *Handle;
Handle current(void);
volatile Sheet *current(void); //! error:17

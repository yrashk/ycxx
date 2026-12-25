// N3220 6.7.7.2p2 and 6.7.7.4p14. The second result loses its pointee qualifier.
struct Page;
const struct Page *current(void);
struct Page *current(void); //! error:14

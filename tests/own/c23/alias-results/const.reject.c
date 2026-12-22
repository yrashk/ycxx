// N3220 6.7.7.2p2 and 6.7.7.4p14. The tag spelling drops pointee const.
typedef struct Page Sheet;
const Sheet *current(void);
struct Page *current(void); //! error:14

// N3220 6.7.3.4p9 and 6.7.7.4p14. Matching layouts cannot substitute for tag identity.
struct Left { int value; };
struct Right { int value; };
struct Left *select_item(void);
struct Right *select_item(void); //! error:15

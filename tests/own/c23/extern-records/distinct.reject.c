// N3096 6.2.7 and 6.7p4. Equal layouts cannot reconcile distinct tags.
struct Source { int value; };
struct Target { int value; };
extern struct Source item;
struct Target item = {7}; //! error:15

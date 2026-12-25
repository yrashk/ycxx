// N3220 6.7.1p4 and 6.7.7.4p14. The second callback parameter type loses pointee const.
typedef struct Context State;
typedef int (*Action)(const State *);
typedef int (*Action)(struct Context *); //! error:15

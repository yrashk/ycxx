// N3220 6.7.3.4p9 and 6.7.7.2p2. Identical member lists cannot merge distinct tags.
struct First { int id; };
struct Second { int id; };
typedef struct First *Handle;
typedef struct Second *Handle; //! error:24

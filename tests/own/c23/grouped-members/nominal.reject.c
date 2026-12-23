// XFAIL: clang #4476 Clang accepts distinct callback parameter tags despite N3096 6.2.7.
typedef struct Source Input;
typedef struct Destination Output;
struct Route { int (*send)(Input *); };
struct Route { int (*send)(Output *); }; //! error:8

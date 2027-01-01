// N3096 6.7.2.2p6-7, 6.7.2.3 and 6.7.8.
enum Code : short;
typedef enum Code : int { Done } Result;
//! error@3:14

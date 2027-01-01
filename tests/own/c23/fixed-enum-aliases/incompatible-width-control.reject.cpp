// [dcl.typedef]. These two opaque types are distinct.
enum Segment : unsigned short;
enum Tick : long;
typedef enum Segment Count;
typedef enum Tick Count;
//! error@5:19

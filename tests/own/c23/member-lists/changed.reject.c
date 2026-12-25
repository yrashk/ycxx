// N3220 6.2.7p1 and 6.7.3.4p1. Changing only the second bound changes the member type.
typedef unsigned int Count;
struct Policy { Count flags, probes[2]; char tag; };
struct Policy { Count flags; Count probes[3]; char tag; }; //! error:8

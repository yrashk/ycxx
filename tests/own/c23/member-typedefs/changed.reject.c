// N3220 6.7.3.4p1,4 and 6.7.9p3. The typedef denotes signed int in the first definition.
typedef int Sample;
struct Signal { Sample value; };
struct Signal { unsigned int value; }; //! error:8

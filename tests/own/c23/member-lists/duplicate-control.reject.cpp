// [class.mem]. The two declarators introduce the same member name.
typedef unsigned int Count;
struct Policy { Count repeat,
    repeat[2]; char tag; }; //! error

typedef int GroveCallback(int);
struct Grove {
    GroveCallback call; //! error:19
};
// N3096 6.7.2.1p3. A function cannot be a structure member.

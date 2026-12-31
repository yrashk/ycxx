// N3220 6.2.7 and 6.7.3.4. Equal byte offsets do not erase the width change.
struct Mark { char first; unsigned : 3; char last; };
struct Mark { char first; unsigned : 4; char last; }; //! error:8

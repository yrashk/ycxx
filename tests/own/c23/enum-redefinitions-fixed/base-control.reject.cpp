// [dcl.enum]. The opaque declaration fixes the underlying type.
enum Code : int;
enum Code : unsigned int { Ready = 7 }; //! error

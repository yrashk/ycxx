// N3220 6.2.3p1 and 6.7.1p4. Separate enum tags share the ordinary identifier name space.
enum First : int { shared = 1 };
enum Second : int { shared = 2 }; //! error:21

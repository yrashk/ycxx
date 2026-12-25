// N3096 6.2.3. Enumerators introduced by distinct tags share the ordinary name space.
enum First { Shared = 1 };
enum Second { Shared = 2 }; //! error:15

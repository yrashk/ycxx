struct Origin { explicit Origin(int); };

struct First : Origin { using Origin::Origin; };
struct Second : Origin { using Origin::Origin; };
struct Shared : First, Second { using First::First; using Second::Second; };
struct Wrapper : virtual Shared { using Shared::Shared; };
Wrapper separate_origins(1);  //! error

struct Virtual : virtual Origin { using Origin::Origin; };
struct Mixed : Virtual, First { using Virtual::Virtual; using First::First; };
Mixed virtual_and_nonvirtual(1);  //! error

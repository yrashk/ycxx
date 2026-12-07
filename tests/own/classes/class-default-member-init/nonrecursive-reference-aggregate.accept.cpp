// [dcl.init.aggr]/13: only selecting the initializer being checked causes recursion.
struct Omitted;
extern Omitted omitted;
struct Omitted {
  const Omitted& first = omitted;
  const Omitted& second = Omitted{.second = omitted};
};
Omitted omitted{omitted, omitted};

struct Explicit;
extern Explicit explicit_elements;
struct Explicit {
  const Explicit& first{Explicit{explicit_elements, explicit_elements}};
  const Explicit& second = explicit_elements;
};
Explicit explicit_elements{explicit_elements, explicit_elements};

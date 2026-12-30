struct Four { unsigned a; };
struct Eight { unsigned a, b; };
struct Twelve { unsigned a, b, c; };
struct Sixteen { unsigned a, b, c, d; };

static_assert(sizeof(Four) == 4 && sizeof(Eight) == 8);
static_assert(sizeof(Twelve) == 12 && sizeof(Sixteen) == 16);

bool peer_arg(Four x);
bool peer_arg(Eight x);
bool peer_arg(Twelve x);
bool peer_arg(Sixteen x);

Four read_four(const Four* p);
Eight read_eight(const Eight* p);
Twelve read_twelve(const Twelve* p);
Sixteen read_sixteen(const Sixteen* p);

bool peer_result_four();
bool peer_result_eight();
bool peer_result_twelve();
bool peer_result_sixteen();

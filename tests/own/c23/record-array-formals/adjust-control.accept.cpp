// [dcl.fct] and [dcl.array]. The adjusted type is a pointer to const.
struct Stamp { long whole; long fraction; };
using Reading = Stamp;
int schedule(const Stamp times[2]);
int schedule(const Reading []);
int schedule(const Stamp *);
static_assert(__is_same(decltype(&schedule), int (*)(const Stamp *)));

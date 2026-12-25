// [dcl.fct] and [dcl.link]. The incomplete parameter and its completed alias denote one type.
struct GroveSettings;
using Alias = GroveSettings;
extern "C" int acquire(GroveSettings);
struct GroveSettings { int flags; };
extern "C" int acquire(const Alias settings);

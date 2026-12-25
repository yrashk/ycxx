// C++ control for a qualified pointer declarator through a synonym.
typedef struct { int ordinal; } SourcePacket;
using AccessPacket = SourcePacket;

constexpr int missing(const SourcePacket *, const SourcePacket *);

constexpr int missing(const AccessPacket *const first, const AccessPacket *last)
{
    return first == nullptr || last == nullptr;
}

constexpr SourcePacket present{43};
static_assert(missing(&present, &present) == 0);
static_assert(missing(nullptr, &present) == 1);

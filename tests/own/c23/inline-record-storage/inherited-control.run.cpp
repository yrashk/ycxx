// [basic.link] and [basic.start.static]. The second declaration denotes the same zero-initialized object.
// EXIT: 0
struct Pair { int x; int y; };
static Pair item;
extern Pair item;

int main()
{
    return item.y;
}

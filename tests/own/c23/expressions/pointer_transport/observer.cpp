extern "C" {
#include "api.h"
}

// The provider knows only the tag. Both copies must refer to this same object.
struct Context { int bias; };
static Context context{17};
static int current = 39;

static_assert(sizeof(Cell) == 16);
static_assert(sizeof(Task) == 24);

extern "C" int adjust(int n) {
    return 3 * n - 7;
}

extern "C" int observe(Cell cell, Task task) {
    if (cell.mask != 0x89abcdefu || cell.slot != &current) return 1;
    if (task.owner != &context || task.apply != adjust || task.ticket != 0xfedcba98u) return 2;
    *cell.slot = task.apply(task.owner->bias);
    cell.slot = nullptr;
    cell.mask = 0;
    task.owner = nullptr;
    task.apply = nullptr;
    task.ticket = 1;
    return cell.slot || cell.mask || task.owner || task.apply || task.ticket != 1;
}

int main() {
    Cell cell{0x89abcdefu, &current};
    Task task{&context, adjust, 0xfedcba98u};
    Cell a = copy_cell(cell);
    Task b = copy_task(task);
    if (a.mask != cell.mask || a.slot != &current) return 1;
    if (b.owner != &context || b.apply != adjust || b.ticket != task.ticket) return 2;
    if (b.apply(*a.slot) != 110) return 3;
    if (forward(a, b)) return 4;
    if (current != 44 || a.mask != 0x89abcdefu || a.slot != &current) return 5;
    if (b.owner != &context || b.apply != adjust || b.ticket != 0xfedcba98u) return 6;
    a.slot = nullptr;
    b.apply = nullptr;

    union U pointer;
    pointer.p = &current;
    union U saved = copy_union(pointer);
    if (saved.p != &current || *saved.p != 44) return 7;
    union U number;
    number.n = 0xe2cb4319u;
    union U high = copy_union(number);
    if (high.n != 0xe2cb4319u) return 8;
    return cell.slot != &current || task.apply != adjust;
}

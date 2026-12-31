// [basic.start.static] and [dcl.init.aggr]. Compare the final values of the fixed prefix.
// EXIT: 0
struct Report { int id; int count; };
Report pending;
Report blank{};
Report ordered{37, 61};
Report named{0, 79};
Report revised{83, 97};

int main()
{
    if (pending.id != 0 || pending.count != 0 || blank.id != 0 || blank.count != 0)
        return 1;
    if (ordered.id != 37 || ordered.count != 61 || named.id != 0 || named.count != 79)
        return 2;
    return revised.id != 83 || revised.count != 97;
}

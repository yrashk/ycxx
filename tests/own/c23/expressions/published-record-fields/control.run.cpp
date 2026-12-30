// [basic.scope.block], [expr.ref], [expr.eq]
// EXIT: 0
struct Board {
    int start;
    int *link;
    int count;
};
struct Local {
    int count;
};

int target = 2;
const Board state = { 7, &target, 19 };

int main() {
    if (state.count != 19 || state.link == nullptr)
        return 1;
    {
        Local state = { 21 };
        if (state.count != 21)
            return 2;
    }
    if (state.start != 7 || state.link != &target)
        return 3;
    return 0;
}

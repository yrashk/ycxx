// [conv.ptr]. Both a zero literal and nullptr initialize pointers in C++.
int *first = {0};
static int *second = nullptr;

int main() {
    static int *third = {nullptr};
    return first != nullptr || second != nullptr || third != nullptr;
}

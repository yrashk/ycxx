// [basic.link] and [dcl.init.aggr]. Explicit extern gives external linkage.
extern const int items[3];
const int items[3] = {8, -1};

int main() {
    return items[0] != 8 || items[1] != -1 || items[2];
}

extern "C" int descend(int n);

static int *live[6];
static int depth;
static int calls;

extern "C" int visit(int *value, int *scratch) {
    ++calls;
    if (depth >= 3 || !value || !scratch || value == scratch)
        return 1;
    for (int i = 0; i < 2 * depth; ++i) {
        if (value == live[i] || scratch == live[i])
            return 2;
    }
    int n = 2 - depth;
    if (*value != n || *scratch != 0)
        return 3;
    *value = n + 17;
    *scratch = n + 43;
    live[2 * depth] = value;
    live[2 * depth + 1] = scratch;
    ++depth;
    int result = n ? descend(n - 1) : 0;
    --depth;
    live[2 * depth] = nullptr;
    live[2 * depth + 1] = nullptr;
    if (*value != n + 17 || *scratch != n + 43)
        return 4;
    return result;
}

int main() {
    int result = descend(2);
    if (result)
        return result;
    return calls != 3 || depth != 0;
}

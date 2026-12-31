extern "C" int revisit(int n);

static int *first;
static int visits;
static bool failed;

extern "C" void examine(int *value) {
    ++visits;
    if (visits == 1) {
        if (*value != 13)
            failed = true;
        first = value;
        *value = 91;
    } else {
        if (value != first || *value != 14)
            failed = true;
        first = nullptr;
    }
}

int main() {
    int result = revisit(13);
    return result != 15 || visits != 2 || failed;
}

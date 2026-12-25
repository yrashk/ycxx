extern "C" {
extern int prior;
extern int later;
extern int both;
}

int main() {
    if (prior != 37)
        return 1;
    if (later != -19)
        return 2;
    if (both != 53)
        return 3;
    both = prior + later;
    if (both != 18)
        return 4;
    return 0;
}

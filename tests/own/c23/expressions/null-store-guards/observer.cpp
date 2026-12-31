using Check = int (*)(int);
struct Service { int marker; const char *message; Check ready; };
extern "C" int process_message(Service *, int);

static int ready(int code)
{
    return code + 1;
}

int main()
{
    const char text[] = "sentinel";
    Service live{53, text, ready};
    Service absent{61, text, nullptr};
    if (process_message(nullptr, 31) != -11)
        return 1;
    if (process_message(&live, 17) != -13 || live.message != text || live.marker != 53 || live.ready != ready)
        return 2;
    // Both post-store conditions would be true, so the earlier guard wins.
    if (process_message(&absent, 31) != -23 || absent.message != nullptr || absent.marker != 61 || absent.ready != nullptr)
        return 3;
    if (process_message(&live, 31) != -37 || live.message != nullptr || live.marker != 53 || live.ready != ready)
        return 4;
    live.message = text;
    if (process_message(&live, 43) != 43 || live.message != nullptr || live.marker != 53 || live.ready != ready)
        return 5;
    return 0;
}

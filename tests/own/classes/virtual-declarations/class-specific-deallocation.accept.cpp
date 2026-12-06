struct Root {
    static void operator delete(void* storage) noexcept { ::operator delete(storage); }
    constexpr virtual ~Root() {}
};

int main() {
    return 0;
}

struct Root {
    virtual ~Root() = default;
};

void end_lifetime(Root& object) {
    object.Root::~Root();
}

int main() {
    return 0;
}

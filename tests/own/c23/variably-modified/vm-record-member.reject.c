void declare_record(int width) {
    struct Matrix {
        int (*row)[width]; //! error
    };
}

// #2888, [expr.cast] and [expr.reinterpret.cast]
// CHECKS: array-pointer-one-dimensional-roundtrip array-pointer-two-dimensional-roundtrip array-pointer-cv-roundtrip array-pointer-void-and-qualification-controls

#include "../coverage-checks.h"

template<class Left, class Right>
struct SameType {
    static constexpr bool value = false;
};

template<class Type>
struct SameType<Type, Type> {
    static constexpr bool value = true;
};

int main() {
    ycxx_test::Checks<4> checks;

    int row[4]{3, 5, 7, 11};
    int* row_as_object_pointer = (int*)&row;
    auto restored_row = (int (*)[4])row_as_object_pointer;
    bool same_row = restored_row == &row;
    if (same_row)
        (*restored_row)[2] = (*restored_row)[1] + 14;
    checks.check("array-pointer-one-dimensional-roundtrip",
                 same_row && row[2] == 19 && SameType<decltype(restored_row), int (*)[4]>::value);

    int matrix[2][3]{{2, 4, 6}, {8, 10, 12}};
    int* matrix_as_object_pointer = (int*)&matrix;
    auto restored_matrix = (int (*)[2][3])matrix_as_object_pointer;
    bool same_matrix = restored_matrix == &matrix;
    if (same_matrix)
        (*restored_matrix)[1][1] = (*restored_matrix)[0][2] + 17;
    checks.check("array-pointer-two-dimensional-roundtrip",
                 same_matrix && matrix[1][1] == 23 &&
                 SameType<decltype(restored_matrix), int (*)[2][3]>::value);

    const volatile int qualified[2][3]{{7, 13, 19}, {29, 31, 37}};
    auto qualified_as_object_pointer = (const volatile int*)&qualified;
    auto restored_qualified = (const volatile int (*)[2][3])qualified_as_object_pointer;
    checks.check("array-pointer-cv-roundtrip",
                 restored_qualified == &qualified && (*restored_qualified)[1][2] == 37 &&
                 SameType<decltype(qualified_as_object_pointer), const volatile int*>::value &&
                 SameType<decltype(restored_qualified), const volatile int (*)[2][3]>::value);

    void* erased = &row;
    auto from_void = (int (*)[4])erased;
    auto same_shape = static_cast<const int (*)[2][3]>(&matrix);
    checks.check("array-pointer-void-and-qualification-controls",
                 from_void == &row && (*from_void)[2] == 19 &&
                 same_shape == &matrix && (*same_shape)[1][1] == 23);
    checks.report();
    return checks.passed() ? 0 : 1;
}

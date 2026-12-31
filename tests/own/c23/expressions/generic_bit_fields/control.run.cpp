// [dcl.type.decltype], [class.bit], [conv.prom] and [expr.unary.op].
// EXIT: 0
#include "fields.h"

int classify(Widths *p) {
    static_assert(__is_same(decltype(p->s8), int));
    static_assert(__is_same(decltype(p->u16), unsigned int));
    static_assert(__is_same(decltype(+p->s3), int));
    static_assert(__is_same(decltype(+p->u3), int));
    static_assert(__is_same(decltype(+p->u8), int));
    static_assert(__is_same(decltype(+p->u16), int));
    static_assert(__is_same(decltype(+p->s32), int));
    static_assert(__is_same(decltype(+p->u32), unsigned int));
    return 0;
}

int main() {
    return classify(nullptr);
}

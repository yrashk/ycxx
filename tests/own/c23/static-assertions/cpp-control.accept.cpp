// C++ [dcl.pre] and [expr.const]. Check both message forms and skipped operands.
static_assert(2 + 3 * 4 == 14, "multiplication precedes addition");
static_assert(true || 3 / 0);
static_assert((false ? 7 / 0 : 13) == 13);

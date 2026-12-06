// CHECKS: copied-template-value copied-integer-value
#include "../../coverage-checks.h"
struct TemplateAssigned {
    int value;

    template<class Tag = void>
    void operator=(TemplateAssigned&&);
};

struct IntegerAssigned {
    int value;
    void operator=(int);
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    TemplateAssigned template_source;
    template_source.value = 37;
    const TemplateAssigned& template_lvalue = template_source;
    TemplateAssigned copied_template(template_lvalue);

    IntegerAssigned integer_source;
    integer_source.value = 53;
    const IntegerAssigned& integer_lvalue = integer_source;
    IntegerAssigned copied_integer(integer_lvalue);
    checks.check("copied-template-value", bool(copied_template.value == 37));
    checks.check("copied-integer-value", bool(copied_integer.value == 53));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

// [dcl.attr.grammar]
[[using grammar_test: probe(token_scope::name, [[]]), marker]]
int prefixed_attribute;

void parenthesized_lambda_index() {
  int values[1]{};
  values[([] { return 0; }())] = 1;
}

int (nested_id [[maybe_unused]]) = 0;

[[using grammar_test: probe(token_scope::name, [[]]), grammar_test::marker]] //! error
int explicitly_scoped_attribute;

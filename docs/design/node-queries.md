# Semantic node queries

A check catalog can embed a JSON query that selects occurrences in ycxx's analyzed
C++ tree. The SDK exposes the same query for tools that want a list of matches.
A query takes one analyzed AST root and visits it in preorder with the existing
`ast::Red` cursor. Each match carries the node and its item-relative token range.
Two occurrences of an interned node have distinct ranges.

Each query object has one operator. `kind` selects a documented semantic node
kind. `call` covers ordinary and member call nodes, including overloaded
assignment. `callee` matches those nodes when the analyzed tree records the
statically selected function. A name applies to every overload with the same
qualified name. Its leading `::` is optional, and a name with no qualifier
selects a global declaration. `all`, `any`, and `not` combine queries.
`parent`, `ancestor`, `child`, and `descendant`
ask whether any node in the indicated relation matches the nested query. These
relations are strict. The position returned is that of the node selected by the
outer query.

Relations operate on the analyzed tree, which includes implicit conversions.
Use `descendant` if a conversion can appear between the two nodes. A call
through a function pointer has a call node and no statically selected callee.
The results stay within the supplied root, and ancestor tests use its cursor's
parent chain.

For example, this query finds calls to `acme::poll` lexically inside a while loop.

```json
{
  "all": [
    { "kind": "call" },
    { "callee": "acme::poll" },
    { "ancestor": { "kind": "while" } }
  ]
}
```

The Draft 2020-12 schema rejects unknown operators and node kinds before
evaluation. Tool consumers can reuse the schema supplied by the SDK and compile
a query once for use over multiple roots. Project builds cache the findings for
each translation unit in a build request. Ownership and effect verification use
the compiler's policy analysis.

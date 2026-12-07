# Upstream JSON test vectors

These files are mirrored byte for byte so the CTest runner works offline. The
two MIT licenses are kept beside their respective fixtures.

- `json/` contains the full `test_parsing/` corpus from JSONTestSuite at
  `1ef36fa01286573e846ac449e8683f8833c5b26a`. Fixtures with malformed byte sequences,
  NUL bytes, or raw invisible characters live under `json/inputs/` with an extra `.bin`
  suffix. The runner reads every fixture in binary mode.
  [Upstream snapshot](https://github.com/nst/JSONTestSuite/tree/1ef36fa01286573e846ac449e8683f8833c5b26a/test_parsing)
- `schemas/` contains every top-level JSON file from the unified validation
  corpus in JSON Schema Test Suite at `e2a68a15cd490750fd6b95e604e4054d7d978d1f`.
  `validation-test-schema.json` is the upstream description of those fixture
  files. [Upstream snapshot](https://github.com/json-schema-org/JSON-Schema-Test-Suite/tree/e2a68a15cd490750fd6b95e604e4054d7d978d1f/validation)

## How the runner uses the fixtures

`unit.json_syntax_vectors` sends every `y_` and `n_` fixture through both
entry points of the shared C++ parser. Ordinary parsing retains duplicate object
members, while strict configuration parsing rejects them. The two duplicate
member fixtures exercise that policy. Accepted strict values also pass a
serialize, reparse, and equality check. The `i_` fixtures have a discretionary
outcome upstream. The runner applies ycxx's UTF-8, surrogate, BOM and nesting
policies to those fixtures and exercises the numeric range cases without
assigning them a conformance verdict.

`unit.json_schema_vectors` selects Draft 2020-12 groups from the unified
corpus using upstream's `compatibility` rules. The enabled fixture names and
the local-reference groups are listed in `../conformance_test.cpp`. That runner
also accounts for four deferred groups in otherwise enabled files. They depend
on Unicode regex property escapes or `unevaluatedProperties`. Other preserved
fixture files cover capabilities outside the current validator, including
external and dynamic references, vocabulary handling and annotation-dependent
assertions. The suite checks compatible, enabled cases against the C++ validator
directly. A schema error fails an enabled case even when its instance is
expected to be invalid.

To refresh the data, update the two pins above and copy the corresponding
upstream directories and license files while preserving fixture bytes. Keep the raw-byte
fixtures under `json/inputs/`. Run both
CTest targets and review any changed groups, dialect labels or expectations.

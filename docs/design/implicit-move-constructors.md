# Implicit move construction of ordinary wrappers

The class completion step shares its implicit declaration decision with the existing special-member classification. The new constructor applies to a namespace-scope class whose implicit copy is deleted and whose implicit move is available and nontrivial. The first native slice uses ordinary scalar and class fields without base subobjects. A user-declared copy, move, assignment or destructor suppresses the implicit move according to [class.copy.ctor].

Class completion builds initializers from the corresponding fields of the source xvalue in declaration order. Class fields use ordinary direct initialization and the enclosing class's access. The initial slice reuses the expression-level `noexcept` check to require proven nonthrowing construction and destruction for those fields. The proof is conservative because a completed member's later destruction is outside the move constructor. An initializer that cannot be proved usable leaves the existing constructor selection and diagnostics in place. The generated member is public and inline, and its class retains its aggregate classification. [class.copy.ctor], [over.match.ctor], and [except.spec].

The existing member-reference walk requests the prepared definition only when code uses its entity. Emission reuses member initialization and applies the inline coalescing rules to the synthesized symbol. Array, reference and base subobject work and broader exception cases continue in [#244](https://github.com/yrashk/ycxx/issues/244). [#747](https://github.com/yrashk/ycxx/issues/747).

## The general implicit move

`Program::declare_move_constructor` declares the implicit move constructor of every other class
where it would not do what the copy does (`Classes::moves_subobject`): a base or member, or an
array of them, is moved by a constructor of its own or by a selected constructor template.
`classify_special_member` runs overload resolution for each subobject from an xvalue.

- A result defined as deleted is not declared ([over.match.funcs.general]/8), so an rvalue
  selects the copy.
- A nontrivial result, or a trivial one called for its exception specification, is registered
  with `defaulted_constructors_`. `copy_constructor_root` with `move` set defines it, and
  `defaulted_nonthrowing` gives its exception specification, as for a constructor defaulted on
  its first declaration ([except.spec]/8).
- The member is public and inline. It does not change whether the class is trivial for calls,
  because a subobject with a nontrivial move already made it nontrivial.
- `prepare_move_constructor` above steps aside once a move is declared.
- Unions, closures and classes whose layout needs virtual support keep their earlier paths.

[#244](https://github.com/yrashk/ycxx/issues/244)

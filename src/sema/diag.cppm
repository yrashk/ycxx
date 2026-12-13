// The parser's and sema's diagnostics (query-engine.md §A1.7: diagnostics are values). Each kind
// carries its severity and message as an annotation, so the table is derived by reflection, as
// the lexer's is (ycxx.lex:diag). A diagnostic is located at `Loc{item, token offset}` (ast.md
// §8.2) and its arguments are integers or handles: `{N}` is argument N in decimal, `{N:n}` a
// `NameId`'s spelling, `{N:t}` a `QualType` as written, `{N:k}` a token kind's spelling, `{N:c}`
// a string literal constant's text, `{N:r}` why an evaluation is not constant (`reason_arg`).
export module ycxx.sema:diag;

import std;
import ycxx.engine;
import ycxx.interp;
import ycxx.lex;

export namespace ycxx::sema {

using lex::Severity;

struct message {
  Severity severity;
  char text[120];
  lex::Warning warning = lex::Warning::uncontrolled;
};

enum class Diag : std::uint32_t {
  // [gram]: syntax
  expected_token [[=message{Severity::error, "expected '{0:k}'"}]] = 1,
  expected_expression [[=message{Severity::error, "expected an expression"}]],
  type_as_expression [[=message{Severity::error, "unexpected type name '{0:n}': expected an expression"}]],
  local_class_odr_use [[=message{Severity::error, "a member of a local class cannot use '{0:n}', a variable of the enclosing function"}]],
  local_class_member_template [[=message{Severity::error, "a local class cannot have a member template"}]],
  local_class_static_data_member [[=message{Severity::error, "a local class cannot have a static data member"}]],
  local_class_friend_definition [[=message{Severity::error, "a friend function cannot be defined in a local class"}]],
  elaborated_template_param [[=message{Severity::error, "template parameter '{0:n}' after a class-key"}]],
  elaborated_typedef [[=message{Severity::error, "typedef-name '{0:n}' after a class-key or 'enum'"}]],
  typedef_linkage_class_member [[=message{Severity::error, "class with a typedef name for linkage has a disallowed member"}]],
  typedef_linkage_class_base [[=message{Severity::error, "class with a typedef name for linkage has a base class"}]],
  typedef_linkage_class_initializer [[=message{Severity::error, "class with a typedef name for linkage has a default member initializer"}]],
  typedef_linkage_class_lambda [[=message{Severity::error, "class with a typedef name for linkage contains a lambda-expression"}]],
  typedef_definition [[=message{Severity::error, "a function definition cannot be declared 'typedef'"}]],
  using_namespace_name [[=message{Severity::error, "using-declaration names the namespace '{0:n}'"}]],
  using_class_member [[=message{Severity::error, "a using-declaration at namespace scope names the class member '{0:n}'"}]],
  // [namespace.udecl]/3: a member using-declarator names a member of a base class.
  using_not_base [[=message{Severity::error, "a member using-declaration names '{0:t}', which is not a base class of '{1:t}'"}]],
  using_namespace_member [[=message{Severity::error, "a member using-declaration names the namespace member '{0:n}'"}]],
  attributes_not_allowed [[=message{Severity::error, "an attribute-specifier cannot appear here"}]],
  attribute_missing_close [[=message{Severity::error, "an attribute-specifier must end with ']]'"}]],
  qualified_attribute_with_using_prefix [[=message{Severity::error, "an attribute using-prefix cannot be combined with an explicitly qualified attribute"}]],
  array_initializer [[=message{Severity::error, "an array is initialized by a braced list or, for characters, a string literal"}]],
  asm_label_conflict [[=message{Severity::error, "'{0:n}' is given another asm label"}]],
  asm_label_string [[=message{Severity::error, "an asm label is an ordinary string literal"}]],
  sizeof_incomplete [[=message{Severity::error, "the size of '{0:t}', which is incomplete or a function type"}]],
  union_reference [[=message{Severity::error, "a union cannot have a reference member '{0:n}'"}]],
  anonymous_union_access [[=message{Severity::error, "member '{0:n}' of an anonymous union is not public"}]],
  anonymous_union_type [[=message{Severity::error, "a type cannot be declared in an anonymous union"}]],
  anonymous_union_declaration [[=message{Severity::error, "an anonymous union can declare only non-static data members"}]],
  anonymous_union_namespace_static [[=message{Severity::error, "a namespace-scope anonymous union requires 'static'"}]],
  anonymous_union_empty [[=message{Severity::error, "an anonymous union must declare a data member"}]],
  function_definition_in_block [[=message{Severity::error, "a function cannot be defined in a block (is a '}' missing?)"}]],
  extraneous_brace [[=message{Severity::error, "a '}' that closes nothing"}]],
  operator_member_only [[=message{Severity::error, "'{0:n}' must be a member function"}]],
  operator_arity [[=message{Severity::error, "'{0:n}' has the wrong number of parameters"}]],
  operator_postfix_parameter [[=message{Severity::error, "the second parameter of '{0:n}' must have type 'int'"}]],
  operator_needs_class [[=message{Severity::error, "'{0:n}' needs a parameter of class or enumeration type"}]],
  operator_static [[=message{Severity::error, "'{0:n}' cannot be a static member function"}]],
  conversion_decl_type [[=message{Severity::error, "a conversion function cannot specify a separate return type"}]],
  conversion_static [[=message{Severity::error, "a conversion function cannot be static"}]],
  conversion_parameters [[=message{Severity::error, "a conversion function requires an empty parameter list"}]],
  conversion_redeclared [[=message{Severity::error, "redeclaration of conversion function to '{0:t}'"}]],
  invalid_literal_operator_id [[=message{Severity::error, "a literal operator name needs an empty ordinary string and a suffix"}]],
  deprecated_literal_operator_id [[=message{Severity::warning, "a separated suffix in a literal operator name is deprecated"}]],
  literal_operator_scope [[=message{Severity::error, "a literal operator must declare a function belonging to a namespace"}]],
  literal_operator_linkage [[=message{Severity::error, "a literal operator cannot have C language linkage"}]],
  literal_operator_parameters [[=message{Severity::error, "invalid parameters for a literal operator"}]],
  integer_literal_operator_missing [[=message{Severity::error, "no matching integer literal operator '{0:n}'"}]],
  floating_literal_operator_missing [[=message{Severity::error, "no matching floating literal operator '{0:n}'"}]],
  integer_literal_operator_conflict [[=message{Severity::error, "both a raw literal operator and a numeric literal operator template are visible"}]],
  integer_literal_operator_unsupported [[=message{Severity::error, "numeric literal operator template calls are not supported yet"}]],
  string_literal_operator_template_unsupported [[=message{Severity::error, "string literal operator template selection is not supported yet"}]],
  enum_no_type [[=message{Severity::error, "no integral type can hold every value of '{0:n}'"}]],
  enum_increment_truncation [[=message{Severity::warning, "incremented enumerator value {0:i} is not representable in the largest integer type", lex::Warning::enum_too_large}]],
  enum_range_truncation [[=message{Severity::warning, "enumeration values exceed range of largest integer", lex::Warning::enum_too_large}]],
  enum_base_required [[=message{Severity::error, "this declaration of unscoped enumeration '{0:n}' requires an underlying type"}]],
  enum_base_not_integral [[=message{Severity::error, "an enumeration base must name an integral type"}]],
  enum_base_mismatch [[=message{Severity::error, "enumeration '{0:n}' redeclared with a different underlying type"}]],
  enum_scope_mismatch [[=message{Severity::error, "scoped and unscoped declarations of enumeration '{0:n}' conflict"}]],
  enum_redefinition [[=message{Severity::error, "redefinition of enumeration '{0:n}'"}]],
  qualified_opaque_enum [[=message{Severity::error, "an ordinary opaque enumeration declaration requires an unqualified name"}]],
  expected_statement [[=message{Severity::error, "expected a statement"}]],
  expected_declaration [[=message{Severity::error, "expected a declaration"}]],
  expected_type_specifier [[=message{Severity::error, "expected a type specifier"}]],
  expected_declarator [[=message{Severity::error, "expected a declarator"}]],
  expected_unqualified_id [[=message{Severity::error, "expected an identifier"}]],
  unexpected_token [[=message{Severity::error, "unexpected '{0:k}'"}]],
  unexpected_identifier [[=message{Severity::error, "unexpected identifier '{0:n}'"}]],
  not_supported [[=message{Severity::error, "'{0:k}' is not supported yet"}]],
  not_supported_name [[=message{Severity::error, "'{0:n}' is not supported yet"}]],
  module_declaration_position [[=message{Severity::error, "a module declaration must start the translation unit or follow its global module fragment"}]],
  module_repeated_declaration [[=message{Severity::error, "a translation unit can contain only one module declaration"}]],
  module_fragment_position [[=message{Severity::error, "a global module fragment must start a module unit"}]],
  module_global_text_gcc [[=message{Severity::warning, "global module fragment declarations should come from an included file", lex::Warning::global_module}]],
  module_import_unsupported [[=message{Severity::error, "loading named module '{0:n}' is not supported yet"}]],
  module_import_cycle [[=message{Severity::error, "import of '{0:n}' forms a cyclic interface dependency"}]],
  module_namespace_inline_conflict [[=message{Severity::error, "import reaches incompatible inline definitions of namespace '{0:n}'"}]],
  module_import_position [[=message{Severity::error, "a module import must appear at global namespace scope and precede other module declarations"}]],
  module_partition_import_position [[=message{Severity::error, "a partition import must follow a named module declaration"}]],
  module_self_import [[=message{Severity::error, "a module unit cannot import its own primary interface by name"}]],
  module_implicit_import_unsupported [[=message{Severity::error, "a module implementation unit requires loading the primary interface of '{0:n}'"}]],
  module_private_fragment_unsupported [[=message{Severity::error, "private module fragments are not supported yet"}]],
  module_export_position [[=message{Severity::error, "an export declaration must appear at namespace scope in a module interface purview"}]],
  module_export_nested [[=message{Severity::error, "an export declaration cannot appear in another export declaration"}]],
  module_export_internal [[=message{Severity::error, "an export declaration cannot introduce a name with internal linkage"}]],
  module_export_redeclaration [[=message{Severity::error, "cannot export '{0:n}' after a declaration with module linkage"}]],
  module_export_after_unexported [[=message{Severity::error, "cannot export '{0:n}' after a non-exported declaration"}]],
  module_export_using_linkage [[=message{Severity::error, "an exported using-declaration names '{0:n}' without external linkage"}]],
  module_attachment_conflict [[=message{Severity::error, "declaration of '{0:n}' has different module attachment from its previous declaration"}]],
  module_inline_exposure [[=message{Severity::error, "inline function '{1:n}' exposes TU-local function '{0:n}'"}]],
  module_inline_exposure_clang [[=message{Severity::warning, "inline function '{1:n}' exposes TU-local function '{0:n}'", lex::Warning::tu_local_entity_exposure}]],
  module_inline_exposure_gcc [[=message{Severity::warning, "inline function '{1:n}' exposes TU-local function '{0:n}'"}]],
  module_declaration_kind_unsupported [[=message{Severity::error, "this kind of declaration in a named module is not supported yet"}]],
  module_main [[=message{Severity::error, "'main' cannot be attached to a named module"}]],
  openmp_directive [[=message{Severity::error, "this OpenMP directive is not supported yet"}]],
  openmp_standalone_substatement [[=message{Severity::error, "a standalone OpenMP directive cannot be an immediate substatement"}]],
  openmp_clause [[=message{Severity::error, "expected OpenMP static scheduling, order(concurrent), data sharing, num_threads, or integer reduction(+:variable)"}]],
  openmp_loop [[=message{Severity::error, "expected an OpenMP int loop with invariant start and bound, '<', '<=' or '!=', and a positive literal increment"}]],
  openmp_reduction_num_threads [[=message{Severity::error, "num_threads is not supported yet with an OpenMP reduction"}]],
  openmp_shared_reduction [[=message{Severity::error, "an OpenMP variable cannot be both shared and reduced on the same combined loop"}]],
  openmp_private_reduction [[=message{Severity::error, "an OpenMP variable cannot be both private and reduced on the same loop"}]],
  openmp_reduction_nowait [[=message{Severity::error, "nowait is not supported yet with a standalone OpenMP loop reduction"}]],
  openmp_legacy_subtract_reduction [[=message{Severity::error, "OpenMP 6.1 has no implicit subtraction reduction"}]],
  openmp_legacy_subtract_deprecated [[=message{Severity::warning, "subtraction reduction is deprecated in OpenMP 5.2"}]],
  openmp_reduction_original_private [[=message{Severity::error, "an OpenMP worksharing reduction variable must be shared in the enclosing context in GCC compatibility mode"}]],
  openmp_private_bound [[=message{Severity::error, "a private OpenMP loop start or bound is not supported yet"}]],
  openmp_index_data [[=message{Severity::error, "the OpenMP loop index is private and cannot be shared or reduced"}]],
  openmp_atomic_clause [[=message{Severity::error, "expected atomic read, write, update, or compare with valid memory-order clauses"}]],
  openmp_atomic_assignment [[=message{Severity::error, "expected a scalar assignment for OpenMP atomic read or write"}]],
  openmp_atomic_update [[=message{Severity::error, "expected a supported scalar update expression for OpenMP atomic"}]],
  openmp_atomic_compare_form [[=message{Severity::error, "expected an OpenMP signed int extremum or equality update with literal replacement"}]],
  openmp_atomic_compare_braces [[=message{Severity::error, "GCC compatibility requires braces around the OpenMP atomic comparison assignment"}]],
  openmp_atomic_order [[=message{Severity::error, "the memory-order clause is invalid for this OpenMP atomic operation"}]],
  openmp_requires_scope [[=message{Severity::error, "an OpenMP requires directive must appear at file or namespace scope"}]],
  openmp_requires_clause [[=message{Severity::error, "expected one atomic_default_mem_order clause on OpenMP requires"}]],
  openmp_requires_order [[=message{Severity::error, "invalid atomic_default_mem_order argument for this OpenMP compatibility mode"}]],
  openmp_requires_repeated [[=message{Severity::error, "atomic_default_mem_order cannot be repeated in this OpenMP compatibility mode"}]],
  openmp_requires_conflict [[=message{Severity::error, "conflicting OpenMP atomic_default_mem_order requirements"}]],
  openmp_requires_late [[=message{Severity::error, "OpenMP atomic_default_mem_order must precede the affected atomic constructs"}]],
  openmp_atomic_hint [[=message{Severity::error, "expected one OpenMP atomic hint with a valid constant synchronization hint"}]],
  openmp_flush_clause [[=message{Severity::error, "expected an OpenMP flush list or one of seq_cst, acquire, release, or acq_rel"}]],
  openmp_flush_list [[=message{Severity::error, "expected a nonempty OpenMP flush list of named variables"}]],
  openmp_flush_extra_tokens [[=message{Severity::warning, "extra tokens at the end of '#pragma omp flush' are ignored"}]],
  openmp_task_clause [[=message{Severity::error, "expected shared, private, firstprivate, depend, affinity, literal if, scalar final, or in_reduction on an OpenMP task"}]],
  openmp_task_affinity [[=message{Severity::error, "expected a supported named object, array element, or contiguous section in OpenMP task affinity"}]],
  openmp_taskloop_clause [[=message{Severity::error, "expected OpenMP taskloop data, num_tasks, grainsize, if, final, nogroup, reduction, or in_reduction clause"}]],
  openmp_task_reduction_item [[=message{Severity::error, "expected a signed int addition reduction item on the OpenMP task construct"}]],
  openmp_taskloop_extra_tokens [[=message{Severity::warning, "extra tokens after OpenMP taskloop nogroup are ignored"}]],
  openmp_simd_nesting [[=message{Severity::error, "this OpenMP construct is not permitted in a SIMD region"}]],
  openmp_simd_clause [[=message{Severity::error, "expected a supported scalar data, if, simdlen, safelen, order, or nontemporal clause on OpenMP SIMD"}]],
  openmp_simd_reduction [[=message{Severity::error, "expected one automatic int, float, or double addition reduction item on OpenMP SIMD"}]],
  openmp_simd_reduction_conflict [[=message{Severity::error, "an OpenMP SIMD reduction item cannot be an index, a loop bound, or another private item"}]],
  openmp_simd_lastprivate_type [[=message{Severity::error, "the experimental OpenMP SIMD lastprivate clause requires an unqualified supported scalar type"}]],
  openmp_simd_lastprivate_conflict [[=message{Severity::error, "an OpenMP SIMD lastprivate variable cannot also be private"}]],
  openmp_simd_alignment [[=message{Severity::error, "expected distinct pointer or array items and an optional positive literal OpenMP alignment"}]],
  openmp_simd_length [[=message{Severity::error, "OpenMP simdlen must not exceed safelen"}]],
  openmp_simd_concurrent_safelen [[=message{Severity::error, "OpenMP order(concurrent) cannot be combined with safelen on SIMD"}]],
  openmp_simd_loop [[=message{Severity::error, "expected an OpenMP SIMD loop with an automatic int index and a canonical positive step"}]],
  openmp_assume_clause [[=message{Severity::error, "expected a supported assumption clause on OpenMP assume"}]],
  openmp_assume_condition [[=message{Severity::error, "expected an OpenMP assume condition with a supported constant logical value"}]],
  openmp_assume_extra_tokens [[=message{Severity::warning, "extra tokens at the end of '#pragma omp assume' are ignored"}]],
  openmp_assume_body [[=message{Severity::error, "expected a structured statement after OpenMP assume"}]],
  openmp_assume_exit [[=message{Severity::error, "a return is not permitted in this OpenMP assumed region"}]],
  openmp_parallel_condition [[=message{Severity::error, "expected one supported scalar if expression on OpenMP parallel"}]],
  openmp_teams_clause [[=message{Severity::error, "expected supported data sharing, num_teams, or thread_limit on OpenMP teams"}]],
  openmp_teams_body [[=message{Severity::error, "expected a structured statement after OpenMP teams"}]],
  openmp_teams_nesting [[=message{Severity::error, "host OpenMP teams requires the initial task outside other OpenMP regions"}]],
  openmp_teams_default_none [[=message{Severity::error, "an automatic object used by OpenMP teams default(none) requires an explicit data-sharing attribute"}]],
  openmp_distribute_binding [[=message{Severity::error, "this OpenMP distribute requires an enclosing host teams region"}]],
  openmp_distribute_clause [[=message{Severity::error, "expected a supported static dist_schedule clause on OpenMP distribute"}]],
  openmp_distribute_loop [[=message{Severity::error, "expected an OpenMP distribute loop with an automatic int index and a canonical unit step"}]],
  openmp_loop_teams_binding [[=message{Severity::error, "this OpenMP loop bind(teams) requires an enclosing host teams region"}]],
  openmp_loop_binding_combination [[=message{Severity::error, "this OpenMP loop binding does not yet support collapse(2), reduction, or lastprivate"}]],
  openmp_flatten_depth [[=message{Severity::error, "expected OpenMP flatten with depth two"}]],
  openmp_flatten_loops [[=message{Severity::error, "expected two perfectly nested rectangular OpenMP flatten loops with declared int indices"}]],
  openmp_flatten_full_unroll [[=message{Severity::error, "full unroll of an OpenMP flattened loop is unsupported"}]],
  openmp_scope_clause [[=message{Severity::error, "expected a signed-int or float OpenMP scope addition reduction, or nowait"}]],
  openmp_scope_body [[=message{Severity::error, "expected a structured block after OpenMP scope"}]],
  openmp_fuse_clause [[=message{Severity::error, "expected literal looprange(first,count), depth(1), or apply(fused: unroll) on OpenMP fuse"}]],
  openmp_fuse_range [[=message{Severity::error, "OpenMP fuse looprange exceeds the associated loop sequence"}]],
  openmp_fuse_variant_bound [[=message{Severity::error, "the OpenMP fused loop bounds must be invariant across the selected indices"}]],
  openmp_fuse_apply_ignored [[=message{Severity::warning, "extra OpenMP fuse tokens starting at apply are ignored in Clang compatibility mode"}]],
  openmp_fuse_loops [[=message{Severity::error, "expected a sequence of canonical OpenMP fuse loops with int indices"}]],
  openmp_stripe_sizes [[=message{Severity::error, "expected one or two positive literal sizes on OpenMP stripe"}]],
  openmp_stripe_loops [[=message{Severity::error, "expected perfectly nested rectangular OpenMP stripe loops with declared int indices"}]],
  openmp_tile_sizes [[=message{Severity::error, "expected two positive literal sizes on OpenMP tile"}]],
  openmp_tile_loops [[=message{Severity::error, "expected two perfectly nested rectangular OpenMP tile loops with declared int indices"}]],
  openmp_tile_workshare [[=message{Severity::error, "unsupported clause on an OpenMP tiled worksharing loop"}]],
  openmp_taskloop_nogroup_reduction [[=message{Severity::error, "OpenMP taskloop nogroup cannot be used with reduction"}]],
  openmp_taskloop_granularity_nonpositive [[=message{Severity::warning, "OpenMP taskloop granularity must be positive. Using one."}]],
  openmp_taskloop_reduction_conflict [[=message{Severity::error, "an OpenMP taskloop reduction variable cannot have another explicit data-sharing attribute"}]],
  openmp_taskloop_condition [[=message{Severity::error, "the experimental OpenMP taskloop condition requires an integer or Boolean operand or an equality comparison"}]],
  openmp_taskloop_lastprivate_type [[=message{Severity::error, "the experimental OpenMP taskloop lastprivate clause requires an unqualified supported scalar type"}]],
  openmp_taskloop_lastprivate_conflict [[=message{Severity::error, "an OpenMP taskloop lastprivate variable cannot also be shared or private"}]],
  openmp_taskloop_loop [[=message{Severity::error, "expected an OpenMP taskloop with an automatic int index and canonical unit step"}]],
  openmp_taskloop_index_data [[=message{Severity::error, "an OpenMP taskloop index cannot be shared, firstprivate, or reduced"}]],
  openmp_task_depend [[=message{Severity::error, "expected OpenMP task depend(in, out, or inout: automatic scalar list)"}]],
  openmp_task_mutex_depend [[=message{Severity::error, "expected OpenMP task depend(in, out, inout, or mutexinoutset: automatic scalar list)"}]],
  openmp_task_body [[=message{Severity::error, "expected a structured statement after the OpenMP task directive"}]],
  openmp_task_capture [[=message{Severity::error, "an OpenMP task value capture requires a supported scalar type"}]],
  openmp_task_nesting [[=message{Severity::error, "this directive nesting is outside the experimental OpenMP task subset"}]],
  openmp_taskwait_operands [[=message{Severity::error, "expected a bare OpenMP taskwait or scalar depend clauses"}]],
  openmp_taskyield_operands [[=message{Severity::error, "an OpenMP taskyield directive takes no operands"}]],
  openmp_taskyield_extra_tokens [[=message{Severity::warning, "extra tokens at the end of '#pragma omp taskyield' are ignored"}]],
  openmp_taskgroup_operands [[=message{Severity::error, "an experimental OpenMP taskgroup directive takes no clauses"}]],
  openmp_taskgroup_body [[=message{Severity::error, "expected a structured statement after the OpenMP taskgroup directive"}]],
  openmp_unroll_clause [[=message{Severity::error, "expected OpenMP unroll with full, partial, or partial(positive int literal)"}]],
  openmp_unroll_full_bound [[=message{Severity::error, "OpenMP unroll full requires a constant trip count"}]],
  openmp_unroll_expansion [[=message{Severity::error, "the experimental OpenMP unroll expands at most 1024 copies including nested transforms"}]],
  openmp_unroll_association [[=message{Severity::error, "OpenMP worksharing requires an associated loop generated by unroll partial"}]],
  openmp_unroll_lastprivate [[=message{Severity::error, "lastprivate with an OpenMP unroll transformation is not supported yet"}]],
  openmp_critical_clause [[=message{Severity::error, "expected an optional OpenMP critical name and one hint clause"}]],
  openmp_critical_hint [[=message{Severity::error, "expected a valid constant OpenMP critical hint"}]],
  openmp_critical_hint_name [[=message{Severity::error, "this OpenMP critical hint requires a region name"}]],
  openmp_critical_body [[=message{Severity::error, "expected a structured statement after the OpenMP critical directive"}]],
  openmp_critical_nesting [[=message{Severity::error, "an OpenMP critical region cannot be nested inside a critical region of the same name"}]],
  openmp_reduction [[=message{Severity::error, "expected a mutable automatic object or reference of the supported OpenMP reduction type"}]],
  openmp_context [[=message{Severity::error, "experimental OpenMP regions require an ordinary non-constexpr free function"}]],
  openmp_region [[=message{Severity::error, "this statement or expression is not supported inside an OpenMP structured block"}]],
  openmp_parallel_body [[=message{Severity::error, "expected a structured statement after the OpenMP parallel directive"}]],
  openmp_parallel_clause [[=message{Severity::error, "expected an OpenMP parallel clause num_threads, shared, private, firstprivate, or default(shared)"}]],
  openmp_data_item [[=message{Severity::error, "the experimental OpenMP data clause requires a named automatic variable"}]],
  openmp_data_conflict [[=message{Severity::error, "an OpenMP variable cannot be both shared and private in the same region"}]],
  openmp_private_type [[=message{Severity::error, "the experimental OpenMP private clause requires a variable of type int, float, or double"}]],
  openmp_firstprivate_conflict [[=message{Severity::error, "an OpenMP variable has conflicting firstprivate data-sharing list entries"}]],
  openmp_firstprivate_type [[=message{Severity::error, "the experimental OpenMP firstprivate clause requires a variable of type int, float, or double"}]],
  openmp_barrier_operands [[=message{Severity::error, "the OpenMP barrier directive takes no operands"}]],
  openmp_barrier_nesting [[=message{Severity::error, "an OpenMP barrier cannot be closely nested in a worksharing region"}]],
  openmp_workshare_clause [[=message{Severity::error, "expected OpenMP static scheduling, order(concurrent), private, lastprivate, integer reduction, or nowait"}]],
  openmp_generic_loop_clause [[=message{Severity::error, "expected bind, order(concurrent), private, lastprivate, or integer reduction on OpenMP loop"}]],
  openmp_collapse_nest [[=message{Severity::error, "OpenMP collapse(2) requires two perfectly nested rectangular int loops"}]],
  openmp_collapse_combination [[=message{Severity::error, "OpenMP collapse(2) with reduction, unroll, schedule, or nowait is not supported yet"}]],
  openmp_lastprivate_duplicate [[=message{Severity::error, "an OpenMP lastprivate variable may only be listed once"}]],
  openmp_generic_loop_binding [[=message{Severity::error, "OpenMP loop requires explicit binding or a closely enclosing parallel or teams construct"}]],
  openmp_concurrent_api [[=message{Severity::error, "an OpenMP runtime call is not allowed in a concurrent loop"}]],
  openmp_order_modifier_colon [[=message{Severity::warning, "missing ':' after OpenMP order modifier"}]],
  openmp_concurrent_nesting [[=message{Severity::error, "this OpenMP construct is not allowed inside a concurrent loop"}]],
  openmp_lastprivate_index [[=message{Severity::error, "lastprivate requires the predeclared OpenMP worksharing index without another private clause"}]],
  openmp_lastprivate_shared [[=message{Severity::error, "an OpenMP lastprivate index must be shared in the enclosing parallel region"}]],
  openmp_workshare_nesting [[=message{Severity::error, "an OpenMP worksharing region cannot be closely nested in another worksharing region"}]],
  openmp_single_body [[=message{Severity::error, "expected a structured statement after the OpenMP single directive"}]],
  openmp_ordered_clause [[=message{Severity::error, "expected a block-associated OpenMP ordered directive with optional threads"}]],
  openmp_ordered_body [[=message{Severity::error, "an OpenMP ordered directive requires a structured statement"}]],
  openmp_ordered_binding [[=message{Severity::error, "an OpenMP ordered region requires a binding worksharing loop with an ordered clause"}]],
  openmp_single_clause [[=message{Severity::error, "expected an OpenMP single nowait or copyprivate clause"}]],
  openmp_copyprivate_item [[=message{Severity::error, "OpenMP copyprivate requires distinct private writable scalar or pointer items"}]],
  openmp_copyprivate_nowait [[=message{Severity::error, "OpenMP copyprivate with nowait is unavailable in this mode"}]],
  openmp_sections_clause [[=message{Severity::error, "expected OpenMP sections with private, firstprivate, or nowait"}]],
  openmp_sections_firstprivate_shared [[=message{Severity::error, "the compatibility mode requires a firstprivate sections variable to be shared in the enclosing parallel region"}]],
  openmp_parallel_sections_clause [[=message{Severity::error, "expected num_threads, shared, or default(shared) on OpenMP parallel sections"}]],
  openmp_sections_body [[=message{Severity::error, "expected a compound statement after the OpenMP sections directive"}]],
  openmp_section_clause [[=message{Severity::error, "an OpenMP section marker takes no clauses"}]],
  openmp_section_empty [[=message{Severity::error, "expected a statement in this OpenMP section"}]],
  openmp_sections_empty [[=message{Severity::error, "GCC compatibility requires a section inside OpenMP sections"}]],
  openmp_section_one_statement [[=message{Severity::error, "a Clang-compatible OpenMP section has one statement"}]],
  openmp_masked_body [[=message{Severity::error, "expected a structured statement after the OpenMP masked directive"}]],
  openmp_masked_clause [[=message{Severity::error, "the experimental OpenMP masked directive accepts only filter with a signed decimal int value"}]],
  openmp_master_removed [[=message{Severity::error, "OpenMP 6.1 uses masked in place of master"}]],
  openmp_master_deprecated [[=message{Severity::warning, "OpenMP master is deprecated, use masked"}]],
  openmp_master_clause [[=message{Severity::error, "unsupported clause on the legacy OpenMP master construct"}]],
  openmp_parallel_masked_taskloop_if [[=message{Severity::error, "the supported parallel masked taskloop if clause requires the taskloop modifier"}]],
  openmp_masked_nesting [[=message{Severity::error, "an OpenMP masked region cannot be closely nested in a worksharing region in this compatibility mode"}]],
  openmp_masked_team_nesting [[=message{Severity::error, "team-executed regions inside OpenMP masked are not supported yet"}]],
  extended_float_not_supported [[=message{Severity::error, "extended floating-point types are not supported yet"}]],
  float_literal_out_of_range [[=message{Severity::warning, "floating-point literal overflows '{0:t}' and becomes infinity"}]],
  float_literal_underflow_gcc [[=message{Severity::warning, "floating-point literal is too small for '{0:t}' and rounds to zero", lex::Warning::overflow}]],
  float_literal_underflow_clang [[=message{Severity::warning, "floating-point literal is too small for '{0:t}' and rounds to zero", lex::Warning::literal_range}]],
  extraneous_template_head [[=message{Severity::error, "extraneous template parameter list: only a member template of a class template is declared after two"}]],
  // [dcl.spec], [dcl.type]
  duplicate_specifier [[=message{Severity::error, "duplicate '{0:k}'"}]],
  conflicting_specifiers [[=message{Severity::error, "'{0:k}' cannot be combined with the other type specifiers"}]],
  storage_class_conflict [[=message{Severity::error, "a declaration has at most one storage class specifier"}]],
  missing_type_specifier [[=message{Severity::error, "a declaration needs a type specifier"}]],
  // [dcl.spec.auto]
  auto_uninitialized [[=message{Severity::error, "'{0:n}' has a placeholder type and no initializer to deduce it from"}]],
  auto_deduction_failed [[=message{Severity::error, "cannot deduce '{0:t}' from an initializer of type '{1:t}'"}]],
  auto_inconsistent [[=message{Severity::error, "'{0:t}' deduced as '{1:t}' here and as '{2:t}' before"}]],
  auto_list [[=message{Severity::error, "cannot deduce a placeholder type from a braced list of {0} elements"}]],
  // [dcl.type.auto.deduct]/2.1, [temp.deduct.call]/1, [dcl.init.list]/2
  initializer_list_element_undeduced [[=message{Severity::error, "cannot deduce the element type of 'std::initializer_list' from this braced list"}]],
  initializer_list_element_conflict [[=message{Severity::error, "this element deduces '{0:t}' for 'std::initializer_list', conflicting with '{1:t}'"}]],
  initializer_list_undeclared [[=message{Severity::error, "a braced list deduces 'std::initializer_list', which is not declared; include <initializer_list>"}]],
  auto_used_in_initializer [[=message{Severity::error, "'{0:n}' is used in its own initializer, which deduces its type"}]],
  // [dcl.type.class.deduct], [over.match.class.deduct], [temp.deduct.guide]
  class_deduction_uninitialized [[=message{Severity::error, "'{0:n}' has a deduced class type and no initializer to deduce it from"}]],
  class_deduction_declarator [[=message{Severity::error, "the deduced class type '{0:t}' is not the whole declared type of '{1:n}'"}]],
  class_deduction_context [[=message{Severity::error, "use of class template '{0:n}' requires template arguments here"}]],
  class_deduction_failed [[=message{Severity::error, "no deduction guide of class template '{0:n}' matches the initializer"}]],
  class_deduction_ambiguous [[=message{Severity::error, "deduction for class template '{0:n}' is ambiguous"}]],
  class_deduction_explicit [[=message{Severity::error, "copy-list-initialization of '{0:n}' selects an explicit deduction guide"}]],
  class_deduction_inconsistent [[=message{Severity::error, "'{0:n}' deduced as '{1:t}' here and as '{2:t}' before"}]],
  deduction_guide_result [[=message{Severity::error, "a deduction guide for '{0:n}' must return a specialization of it"}]],
  deduction_guide_scope [[=message{Severity::error, "a deduction guide for '{0:n}' must be declared in the scope of the class template"}]],
  deduction_guide_template [[=message{Severity::error, "'{0:n}' does not name a class template a deduction guide can be declared for"}]],
  auto_undeduced [[=message{Severity::error, "'{0:n}' is used before its return type is deduced"}]],
  auto_undeduced_dependency [[=message{Severity::error, "instantiating '{0:n}' failed before its return type could be deduced"}]],
  decltype_auto_alone [[=message{Severity::error, "'decltype(auto)' must be the whole declared type"}]],
  auto_not_allowed [[=message{Severity::error, "a placeholder type is not allowed here"}]],
  constrained_auto_context [[=message{Severity::error, "constrained 'auto' is not supported in this declaration"}]],
  constrained_auto_initializer [[=message{Severity::error, "this constrained 'auto' initializer is not supported"}]],
  placeholder_constraint_unresolved [[=message{Severity::error, "evaluating the constraint of '{0:n}' for this placeholder is not supported"}]],
  binding_requires_auto [[=message{Severity::error, "a structured binding declaration requires 'auto'"}]],
  binding_requires_initializer [[=message{Severity::error, "a structured binding declaration requires an initializer"}]],
  binding_unsupported_type [[=message{Severity::error, "structured bindings for initializer type '{0:t}' are not supported yet"}]],
  expansion_declaration_unsupported [[=message{Severity::error, "this expansion statement declaration is not supported yet"}]],
  expansion_iterating_unsupported [[=message{Severity::error, "iterating expansion statements are not supported yet"}]],
  expansion_tuple_unsupported [[=message{Severity::error, "tuple-like destructuring expansion statements are not supported yet"}]],
  expansion_entity_unsupported [[=message{Severity::error, "this declaration needs distinct expansion-instance entities"}]],
  binding_arity [[=message{Severity::error, "structured binding declares {0} names for an array with {1} elements"}]],
  binding_member_arity [[=message{Severity::error, "structured binding declares {0} names for class '{1:t}' with {2} non-static data members"}]],
  binding_member_access [[=message{Severity::error, "structured binding of non-public member '{0:n}' is not supported"}]],
  binding_bit_field [[=message{Severity::error, "structured binding of bit-field '{0:n}' is not supported yet"}]],
  binding_members_in_bases [[=message{Severity::error, "cannot bind '{0:t}': its non-static data members are not all members of one class"}]],
  binding_tuple_size [[=message{Severity::error, "'std::tuple_size<{0:t}>::value' is not a usable integral constant expression"}]],
  binding_tuple_arity [[=message{Severity::error, "structured binding declares {0} names for tuple-like type '{1:t}' of size {2}"}]],
  binding_tuple_element [[=message{Severity::error, "'std::tuple_element<{0}, {1:t}>' has no member type 'type'"}]],
  object_unusable_destructor [[=message{Severity::error, "object of type '{0:t}' requires a usable destructor"}]],
  destructor_type_mismatch [[=message{Severity::error, "destructor name '{0:n}' does not match object type '{1:t}'"}]],
  binding_unusable_destructor [[=message{Severity::error, "structured binding requires a usable destructor for '{0:t}'"}]],
  binding_temporary_lifetime [[=message{Severity::error, "this structured binding initializer needs unsupported temporary lifetime extension"}]],
  not_captured [[=message{Severity::error, "'{0:n}' is not captured: the lambda has no capture-default"}]],
  cannot_capture [[=message{Severity::error, "'{0:n}' cannot be captured: it is not a local variable"}]],
  nonlocal_lambda_capture_default [[=message{Severity::error, "a non-local lambda cannot have a capture-default"}]],
  capture_twice [[=message{Severity::error, "'{0:n}' is captured twice"}]],
  closure_assignment [[=message{Severity::error, "'{0:t}' has a lambda-capture: its copy assignment is deleted"}]],
  static_lambda_specifier_conflict [[=message{Severity::error, "a static lambda cannot have a capture or be mutable"}]],
  capture_redundant [[=message{Severity::error, "'{0:n}' is captured the way the capture-default already captures"}]],
  this_not_captured [[=message{Severity::error, "'this' is not captured: the lambda has no capture-default"}]],
  trailing_return_needs_auto [[=message{Severity::error, "a function with a trailing return type is declared with 'auto' alone"}]],
  // [dcl.decl], [dcl.fct], [dcl.init]
  void_variable [[=message{Severity::error, "variable '{0:n}' has incomplete type 'void'"}]],
  void_parameter [[=message{Severity::error, "a parameter cannot have type 'void'"}]],
  bound_not_constant [[=message{Severity::error, "an array bound must be a positive integral constant expression"}]],
  invalid_array_element [[=message{Severity::error, "an array element cannot have type '{0:t}'"}]],
  bit_field_width [[=message{Severity::error, "a bit-field width must be an integral constant expression between 1 and 255"}]],
  bit_field_excess_width [[=message{Severity::warning, "width of '{0:n}::{1:n}' exceeds its type: {2} bits requested, the type has {3} bits"}]],
  bit_field_truncated_width [[=message{Severity::warning, "width of bit-field '{0:n}' ({1} bits) exceeds its type and is truncated to {2} bits", lex::Warning::bit_field_width}]],
  bit_field_width_help [[=message{Severity::error, "use a width of {0} bits or less, or choose a type that can store the intended values"}]],
  bit_field_declaration [[=message{Severity::error, "only unqualified integer bit-fields in ordinary records are supported"}]],
  bit_field_initializer [[=message{Severity::error, "a default member initializer on a bit-field is not supported yet"}]],
  unnamed_bit_field_width [[=message{Severity::error, "an unnamed bit-field width must be an integral constant expression between 0 and 255"}]],
  unnamed_bit_field_initializer [[=message{Severity::error, "an unnamed bit-field cannot have a default member initializer"}]],
  unnamed_bit_field_cv [[=message{Severity::error, "an unnamed bit-field cannot be cv-qualified"}]],
  bit_field_address [[=message{Severity::error, "a bit-field has no address"}]],
  const_cast_bit_field [[=message{Severity::error, "const_cast cannot cast a bit-field to a reference"}]],
  reinterpret_casts_away_qualifiers [[=message{Severity::error, "reinterpret_cast from '{0:t}' to '{1:t}' casts away qualifiers"}]],
  reinterpret_rvalue_reference [[=message{Severity::error, "reinterpret_cast cannot cast a prvalue to the reference type '{0:t}'"}]],
  reinterpret_bit_field [[=message{Severity::error, "reinterpret_cast cannot cast a bit-field to a reference"}]],
  bit_field_size [[=message{Severity::error, "sizeof cannot be applied to a bit-field"}]],
  bit_field_reference [[=message{Severity::error, "binding a reference to a bit-field is not supported yet"}]],
  volatile_bit_field [[=message{Severity::error, "access to a volatile bit-field is not supported yet"}]],
  bit_field_conditional [[=message{Severity::error, "a conditional expression designating a bit-field is not supported yet"}]],
  restrict_function_pointer [[=message{Severity::error, "a pointer to a function cannot be restrict-qualified"}]],
  restrict_member_pointer [[=message{Severity::error, "a pointer to member cannot be restrict-qualified"}]],
  member_pointer_owner [[=message{Severity::error, "a pointer-to-member declarator must name a class"}]],
  member_pointer_type [[=message{Severity::error, "cannot form a pointer to a member of type '{0:t}'"}]],
  member_pointer_values [[=message{Severity::error, "this use of a pointer-to-member value is not supported yet"}]],
  member_pointer_operand [[=message{Severity::error, "right operand of '{0:k}' must be a pointer to member, but has type '{1:t}'"}]],
  member_pointer_object [[=message{Severity::error, "left operand of '.*' must be a class object, but has type '{0:t}'"}]],
  member_pointer_arrow_object [[=message{Severity::error, "left operand of '->*' must be a pointer to a class, but has type '{0:t}'"}]],
  member_pointer_wrong_class [[=message{Severity::error, "pointer to member of '{0:t}' cannot be applied to an object of type '{1:t}'"}]],
  member_pointer_protected [[=message{Severity::error, "forming a pointer to protected member '{0:n}' requires a qualifier naming the class granting access"}]],
  pointer_to_reference [[=message{Severity::error, "cannot form a pointer to a reference type '{0:t}'"}]],
  indirection_to_qualified_function [[=message{Severity::error, "cannot form a pointer or reference to qualified function type '{0:t}'"}]],
  noexcept_narrowing [[=message{Severity::error, "narrowing conversion from '{0:t}' to 'bool' in a noexcept-specifier"}]],
  explicit_narrowing [[=message{Severity::error, "narrowing conversion from '{0:t}' to 'bool' in an explicit-specifier"}]],
  explicit_condition_type [[=message{Severity::error, "an explicit-specifier's condition of type '{0:t}' is not a constant convertible to 'bool'"}]],
  explicit_class_condition [[=message{Severity::error, "an explicit-specifier's condition of class type '{0:t}' is not supported yet"}]],
  recursive_noexcept [[=message{Severity::error, "exception specification depends on itself"}]],
  function_returns_function [[=message{Severity::error, "a function cannot return a function or an array"}]],
  function_initialized [[=message{Severity::error, "function '{0:n}' cannot have an initializer"}]],
  new_requires_object [[=message{Severity::error, "cannot allocate an object of type '{0:t}'"}]],
  new_const_uninitialized [[=message{Severity::error, "new of const type '{0:t}' requires an initializer"}]],
  delete_requires_pointer [[=message{Severity::error, "cannot delete an expression of type '{0:t}'; a pointer to object is required"}]],
  allocation_declaration [[=message{Severity::error, "unsupported declaration of '{0:n}'; expected an ordinary global allocation or deallocation function"}]],
  allocation_signature [[=message{Severity::error, "'{0:n}' must return '{1:t}' and take '{2:t}' as its first parameter"}]],
  allocation_template_arity [[=message{Severity::error, "a template '{0:n}' must have two or more parameters"}]],
  allocation_member_static [[=message{Severity::error, "'{0:n}' is a static member function: it cannot be virtual or qualified"}]],
  class_deallocation_missing [[=message{Severity::error, "the class of '{0:t}' declares no single usual '{1:n}'"}]],
  placement_matches_usual_delete [[=message{Severity::error, "usual deallocation function '{0:n}' matches a placement allocation function"}]],
  negative_new_bound [[=message{Severity::error, "array new bound is negative"}]],
  oversized_new_bound [[=message{Severity::error, "array new bound exceeds the maximum allocation size"}]],
  array_too_large [[=message{Severity::error, "array exceeds the maximum object size"}]],
  record_too_large [[=message{Severity::error, "class exceeds the maximum object size"}]],
  new_bound_conversion [[=message{Severity::warning, "converting the array new bound to size_t changes its value from {0:i} to {1:i}", lex::Warning::constant_conversion}]],
  const_uninitialized [[=message{Severity::error, "const variable '{0:n}' must be initialized"}]],
  redefinition [[=message{Severity::error, "redefinition of '{0:n}'"}]],
  default_arg_redefined [[=message{Severity::error, "redefinition of a default argument"}]],
  parameter_in_default_argument [[=message{Severity::error, "parameter '{0:n}' may not appear in a potentially evaluated default argument"}]],
  default_arg_missing [[=message{Severity::error, "missing default argument on a parameter after one with a default"}]],
  default_arg_dependent [[=message{Severity::error, "default arguments of templates are not supported yet"}]],
  default_arg_template_redeclared [[=message{Severity::error, "a redeclaration of a function template cannot add default arguments"}]],
  default_arg_not_allowed [[=message{Severity::error, "a default argument is not allowed here"}]],
  default_arg_not_yet_defined [[=message{Severity::error, "the selected default argument has not yet been defined"}]],
  default_arg_recursive [[=message{Severity::error, "default argument would use itself"}]],
  default_arg_source_line_immediate [[=message{Severity::error, "an immediate invocation that observes the call-site line of a default argument is not supported yet"}]],
  default_arg_source_location_immediate [[=message{Severity::error, "an immediate invocation that observes the call-site location of a default argument is not supported yet"}]],
  source_location_default_member [[=message{Severity::error, "source location in a default member initializer is not supported yet"}]],
  source_location_target [[=message{Severity::error, "__builtin_source_location is not supported on this target"}]],
  source_location_descriptor [[=message{Severity::error, "__builtin_source_location requires the std::source_location::__impl descriptor"}]],
  conflicting_declaration [[=message{Severity::error, "conflicting declaration of '{0:n}'"}]],
  expected_namespace_name [[=message{Severity::error, "expected a namespace name"}]],
  nested_namespace_inline [[=message{Severity::error, "a nested namespace definition cannot be 'inline'"}]],
  namespace_reopened_inline [[=message{Severity::error, "namespace '{0:n}' was first defined without 'inline' and cannot be made inline when reopened"}]],
  nested_namespace_attributes [[=message{Severity::error, "a nested namespace definition takes no attributes"}]],
  overload_not_supported [[=message{Severity::error, "overloading '{0:n}' is not supported yet"}]],
  linkage_conflict [[=message{Severity::error, "'{0:n}' was declared with a different language linkage"}]],
  unknown_linkage [[=message{Severity::error, "unknown language linkage; only \"C\" and \"C++\" are known"}]],
  nonconstant_initializer [[=message{Severity::error, "dynamic initialization of a namespace-scope variable is not supported yet: {0:r}"}]],
  // [dcl.constexpr], [dcl.pre], [expr.const]
  not_constant [[=message{Severity::error, "not a constant expression: {0:r}"}]],
  gcc_static_guard_transform [[=message{Severity::error, "cannot name a static initialization guard for a function signature containing the built-in type trait '{0:n}'"}]],
  static_assert_failed [[=message{Severity::error, "static assertion failed"}]],
  static_assert_failed_message [[=message{Severity::error, "static assertion failed: {0:c}"}]],
  constexpr_uninitialized [[=message{Severity::error, "constexpr variable '{0:n}' must be initialized"}]],
  constexpr_specifiers [[=message{Severity::error, "at most one of 'constexpr', 'consteval' and 'constinit' may appear"}]],
  consteval_not_function [[=message{Severity::error, "'consteval' can only declare a function"}]],
  consteval_destructor [[=message{Severity::error, "a destructor cannot be 'consteval'"}]],
  constinit_automatic [[=message{Severity::error, "'constinit' can only declare a variable with static storage duration"}]],
  constinit_function [[=message{Severity::error, "'constinit' can only declare a variable"}]],
  expected_string_literal [[=message{Severity::error, "expected a string literal"}]],
  pretty_function_context [[=message{Severity::error, "__PRETTY_FUNCTION__ is supported only in namespace-scope function bodies"}]],
  pretty_function_spelling [[=message{Severity::error, "cannot spell this function or template argument for __PRETTY_FUNCTION__"}]],
  unevaluated_string [[=message{Severity::error, "this string cannot have an encoding prefix or a suffix"}]],
  consteval_redeclared [[=message{Severity::error, "'{0:n}' is declared both 'consteval' and not"}]],
  constexpr_redeclared [[=message{Severity::error, "'{0:n}' is declared both 'constexpr' and not"}]],
  // [basic.start.main]
  main_return_type [[=message{Severity::error, "'main' must return 'int'"}]],
  main_parameters [[=message{Severity::error, "'main' must have no parameters or (int, char**)"}]],
  main_specifier [[=message{Severity::error, "'main' cannot be declared '{0:k}'"}]],
  main_not_function [[=message{Severity::error, "'main' at global scope must be a function"}]],
  main_named [[=message{Severity::error, "'main' cannot be used in an expression"}]],
  main_linkage [[=message{Severity::error, "'main' cannot have C language linkage"}]],
  // [basic.lookup.unqual]
  undeclared [[=message{Severity::error, "use of undeclared identifier '{0:n}'"}]],
  // [expr]
  not_assignable [[=message{Severity::error, "expression is not assignable"}]],
  assign_to_const [[=message{Severity::error, "cannot assign to a variable of const-qualified type '{0:t}'"}]],
  invalid_operands [[=message{Severity::error, "invalid operands to binary expression ('{0:t}' and '{1:t}')"}]],
  subscript_arguments [[=message{Severity::error, "the built-in subscript operator for type '{0:t}' takes exactly one argument, not {1}"}]],
  comma_subscript [[=message{Severity::warning, "a top-level comma in a built-in subscript is read as a comma expression"}]],
  braced_subscript [[=message{Severity::error, "a braced-init-list cannot be the index of the built-in subscript operator"}]],
  invalid_operand [[=message{Severity::error, "invalid argument type '{0:t}' to unary expression"}]],
  increment_bool [[=message{Severity::error, "ISO C++17 does not allow incrementing or decrementing a bool"}]],
  not_lvalue_address [[=message{Severity::error, "cannot take the address of an rvalue of type '{0:t}'"}]],
  indirection_not_pointer [[=message{Severity::error, "indirection requires a pointer operand ('{0:t}' invalid)"}]],
  not_callable [[=message{Severity::error, "called object of type '{0:t}' is not a function"}]],
  too_few_arguments [[=message{Severity::error, "too few arguments in call: expected {0}, have {1}"}]],
  too_many_arguments [[=message{Severity::error, "too many arguments in call: expected {0}, have {1}"}]],
  no_conversion [[=message{Severity::error, "cannot convert '{0:t}' to '{1:t}'"}]],
  ambiguous_conversion [[=message{Severity::error, "conversion from '{0:t}' to '{1:t}' is ambiguous"}]],
  dynamic_cast_target [[=message{Severity::error, "invalid dynamic_cast target type '{0:t}'"}]],
  dynamic_cast_operand [[=message{Severity::error, "invalid dynamic_cast operand of type '{0:t}'"}]],
  dynamic_cast_polymorphic [[=message{Severity::error, "runtime dynamic_cast requires a polymorphic source, but '{0:t}' is not polymorphic"}]],
  dynamic_cast_void_operand [[=message{Severity::error, "dynamic_cast to a void pointer requires a pointer to a polymorphic class"}]],
  not_contextually_bool [[=message{Severity::error, "'{0:t}' cannot be converted to bool"}]],
  integer_literal_too_large [[=message{Severity::error, "integer literal is too large for any of its types"}]],
  void_value [[=message{Severity::error, "a void expression has no value"}]],
  incompatible_operands [[=message{Severity::error, "incompatible operand types ('{0:t}' and '{1:t}')"}]],
  pointer_arithmetic_void [[=message{Severity::error, "arithmetic on a pointer to an incomplete or function type '{0:t}'"}]],
  divide_by_zero [[=message{Severity::error, "division by zero in a constant expression"}]],
  // [stmt]
  break_outside_loop [[=message{Severity::error, "'break' outside a loop or switch"}]],
  continue_outside_loop [[=message{Severity::error, "'continue' outside a loop"}]],
  return_value_in_void [[=message{Severity::error, "a void function cannot return a value"}]],
  return_missing_value [[=message{Severity::error, "a non-void function must return a value"}]],
  return_in_constructor_handler [[=message{Severity::error, "'return' is not allowed in a constructor's function-try-block handler"}]],
  redeclared_local [[=message{Severity::error, "redefinition of '{0:n}'"}]],
  case_outside_switch [[=message{Severity::error, "'{0:k}' label not in a switch statement"}]],
  duplicate_case [[=message{Severity::error, "duplicate case value"}]],
  duplicate_default [[=message{Severity::error, "multiple default labels in one switch"}]],
  switch_not_integral [[=message{Severity::error, "switch condition of type '{0:t}' is not an integer or enumeration"}]],
  undeclared_label [[=message{Severity::error, "use of undeclared label '{0:n}'"}]],
  redefined_label [[=message{Severity::error, "redefinition of label '{0:n}'"}]],
  jump_past_init [[=message{Severity::error, "the jump bypasses the initialization of a variable"}]],
  condition_specifier [[=message{Severity::error, "'{0:k}' is not allowed in a condition"}]],
  condition_declarator [[=message{Severity::error, "a condition cannot declare a function or an array"}]],
  // [class], [class.mem], [expr.ref], [dcl.init.aggr], [dcl.init.list]
  catch_all_not_last [[=message{Severity::error, "catch (...) must be the last handler"}]],
  invalid_exception_declaration [[=message{Severity::error, "invalid exception declaration"}]],
  invalid_handler_type [[=message{Severity::error, "invalid exception handler type '{0:t}'"}]],
  incomplete_type [[=message{Severity::error, "'{0:t}' is an incomplete type"}]],
  no_member [[=message{Severity::error, "no member named '{0:n}' in '{1:t}'"}]],
  no_conversion_member [[=message{Severity::error, "no conversion function to '{0:t}' in '{1:t}'"}]],
  // [class.derived], [class.mi]
  base_not_class [[=message{Severity::error, "a base must be a class; '{0:t}' is not one"}]],
  base_substitution [[=message{Severity::error, "substitution could not form the base type '{0:t}'"}]],
  duplicate_base [[=message{Severity::error, "base class '{0:t}' named more than once"}]],
  not_direct_base [[=message{Severity::error, "'{0:t}' is not a direct base of '{1:t}'"}]],
  final_base [[=message{Severity::error, "cannot derive from final class '{0:t}'"}]],
  union_with_base [[=message{Severity::error, "a union cannot have base classes"}]],
  ambiguous_base [[=message{Severity::error, "'{0:t}' is an ambiguous base of '{1:t}'"}]],
  inaccessible_base [[=message{Severity::error, "'{0:t}' is an inaccessible base of '{1:t}'"}]],
  ambiguous_member [[=message{Severity::error, "member '{0:n}' found in more than one base of '{1:t}'"}]],
  // [class.virtual]/2: a virtual base's function overridden in two of its derived classes, neither derived from the other.
  ambiguous_final_overrider [[=message{Severity::error, "virtual function '{0:n}' has more than one final overrider in '{1:t}'"}]],
  ambiguous_conversion_member [[=message{Severity::error, "conversion function to '{0:t}' found in more than one base of '{1:t}'"}]],
  // [class.access]
  private_member [[=message{Severity::error, "'{0:n}' is a private member of '{1:t}'"}]],
  protected_member [[=message{Severity::error, "'{0:n}' is a protected member of '{1:t}'"}]],
  member_of_non_class [[=message{Severity::error, "member reference base type '{0:t}' is not a class"}]],
  arrow_of_non_pointer [[=message{Severity::error, "'->' needs a pointer to a class; '{0:t}' is not one"}]],
  arrow_never_pointer [[=message{Severity::error, "'operator->' of '{0:t}' leads back to '{1:t}' and never yields a pointer"}]],
  redeclared_member [[=message{Severity::error, "redeclaration of member '{0:n}'"}]],
  too_many_initializers [[=message{Severity::error, "too many initializers for '{0:t}'"}]],
  narrowing [[=message{Severity::error, "narrowing conversion from '{0:t}' to '{1:t}' in a braced initializer"}]],
  braces_for_scalar [[=message{Severity::error, "too many braces around the initializer of '{0:t}'"}]],
  bad_designator [[=message{Severity::error, "designator '{0:n}' does not name a later member of '{1:t}'"}]],
  not_a_type [[=message{Severity::error, "'{0:n}' does not name a class"}]],
  using_enum_dependent [[=message{Severity::error, "a using-enum-declarator cannot name dependent type '{0:t}'"}]],
  const_member_assign [[=message{Severity::error, "'{0:t}' has a const member, so its copy assignment is deleted"}]],
  unsupported_copy_assignment [[=message{Severity::error, "the implicit assignment of '{0:t}' is not supported yet for this operation"}]],
  defaulted_copy_assignment_declaration [[=message{Severity::error, "a defaulted assignment operator of this class takes a reference to it and returns an lvalue reference to it"}]],
  defaulted_comparison_declaration [[=message{Severity::error, "a defaulted comparison of '{0:t}' takes two parameters of type 'const {0:t}&' or two of type '{0:t}'"}]],
  defaulted_equality_return [[=message{Severity::error, "a defaulted 'operator==' returns 'bool'"}]],
  defaulted_three_way_placeholder [[=message{Severity::error, "a defaulted 'operator<=>' deduces its return type only from plain 'auto'"}]],
  rewritten_equality_return [[=message{Severity::error, "'operator==' selected for a rewritten comparison returns '{0:t}', not 'bool'"}]],
  three_way_narrowing [[=message{Severity::error, "narrowing conversion from '{0:t}' to '{1:t}' in a three-way comparison"}]],
  comparison_category_missing [[=message{Severity::error, "the built-in '<=>' yields 'std::{0:n}', which is not declared as <compare> declares it; include <compare>"}]],
  mixed_designators [[=message{Severity::error, "either every initializer clause is designated or none is"}]],
  unknown_bound_member [[=message{Severity::error, "a non-static data member cannot be an array of unknown bound"}]],
  class_redefinition [[=message{Severity::error, "redefinition of class '{0:n}'"}]],
  // [class.mfct], [class.this], [class.static]
  this_outside_member [[=message{Severity::error, "'this' can only be used in a non-static member function"}]],
  member_without_object [[=message{Severity::error, "'{0:n}' is a non-static member: it needs an object"}]],
  const_member_call [[=message{Severity::error, "'{0:n}' lacks the const or volatile qualifier of the object it is called on"}]],
  no_viable_function [[=message{Severity::error, "no matching function for call to '{0:n}'"}]],
  ambiguous_call [[=message{Severity::error, "call to '{0:n}' is ambiguous"}]],
  deleted_function [[=message{Severity::error, "'{0:n}' is a deleted function"}]],
  no_viable_constructor [[=message{Severity::error, "no matching constructor for '{0:t}'"}]],
  delegating_initializer_not_alone [[=message{Severity::error, "a delegating constructor must have a sole initializer"}]],
  delegating_constructor_cycle [[=message{Severity::error, "a constructor cannot delegate to itself"}]],
  indirect_delegating_constructor_cycle [[=message{Severity::error, "constructor delegation forms a cycle"}]],
  delegating_copy_unsupported [[=message{Severity::error, "delegation to an implicit or defaulted copy constructor is not supported yet"}]],
  ambiguous_constructor [[=message{Severity::error, "constructing '{0:t}' is ambiguous"}]],
  deleted_constructor [[=message{Severity::error, "constructing '{0:t}' calls a deleted constructor"}]],
  base_unusable_destructor [[=message{Severity::error, "initializing base class '{0:t}' requires a usable destructor"}]],
  return_unusable_destructor [[=message{Severity::error, "returning '{0:t}' requires a usable destructor"}]],
  base_initializer_list_constructor [[=message{Severity::error, "initializer-list constructor overloads for a polymorphic base are not supported yet"}]],
  defaulted_copy_declaration [[=message{Severity::error, "only a default, copy or move constructor without default arguments can be defaulted"}]],
  defaulted_copy_unsupported [[=message{Severity::error, "defaulted copy or move construction of '{0:t}' is not supported for this class"}]],
  defaulted_default_constructor [[=message{Severity::error, "default construction of '{0:t}' by its explicitly defaulted constructor is not supported"}]],
  defaulted_default_constructor_definition [[=message{Severity::error, "explicitly defaulting a default constructor outside its class is not supported for this class"}]],
  defaulted_const_uninitialized [[=message{Severity::error, "default initialization of const type '{0:t}' requires initialized subobjects"}]],
  defaulted_default_delegation [[=message{Severity::error, "delegation to an explicitly defaulted default constructor is not supported yet"}]],
  defaulted_destructor [[=message{Severity::error, "an explicitly defaulted destructor is not supported for this class"}]],
  defaulted_destructor_out_of_class [[=message{Severity::error, "explicitly defaulting a destructor outside its class is not supported yet"}]],
  reference_uninitialized [[=message{Severity::error, "a reference must be initialized"}]],
  bind_to_lvalue [[=message{Severity::error, "an rvalue reference to '{0:t}' cannot bind to an lvalue"}]],
  bind_to_rvalue [[=message{Severity::error, "a non-const lvalue reference to '{0:t}' cannot bind to a temporary"}]],
  reference_member_temporary [[=message{Severity::error, "a reference member cannot bind to a temporary in a constructor"}]],
  return_reference_temporary [[=message{Severity::error, "a returned reference cannot bind to a temporary expression"}]],
  bind_drops_qualifiers [[=message{Severity::error, "binding a reference to '{1:t}' to a value of type '{0:t}' drops qualifiers"}]],
  overload_address [[=message{Severity::error, "the address of the overloaded function '{0:n}' needs a target type"}]],
  immediate_address [[=message{Severity::error, "the address of immediate function '{0:n}' is outside an immediate invocation or context"}]],
  overload_address_none [[=message{Severity::error, "no function '{0:n}' has the target type '{1:t}'"}]],
  overload_address_ambiguous [[=message{Severity::error, "the address of the overloaded function '{0:n}' is ambiguous"}]],
  ambiguous_name [[=message{Severity::error, "reference to '{0:n}' is ambiguous"}]],
  no_namespace_member [[=message{Severity::error, "no member named '{0:n}' in the namespace"}]],
  no_friend_match [[=message{Severity::error, "friend declaration of '{0:n}' matches no earlier declaration"}]],
  friend_template_exception_specification [[=message{Severity::error, "friend declaration of '{0:n}' has a different exception specification"}]],
  inline_friend_requires_prior [[=message{Severity::error, "an inline friend declaration of '{0:n}' requires a prior inline declaration or a definition"}]],
  not_a_namespace [[=message{Severity::error, "'{0:n}' is not a namespace or class"}]],
  static_outside_class [[=message{Severity::error, "'static' can only be specified inside the class definition"}]],
  static_constructor [[=message{Severity::error, "a constructor cannot be 'static'"}]],
  virtual_placement [[=message{Severity::error, "'virtual' is only allowed on the first declaration of a non-static member function"}]],
  virtual_constructor [[=message{Severity::error, "a constructor cannot be 'virtual'"}]],
  virtual_member_template [[=message{Severity::error, "a member function template cannot be 'virtual'"}]],
  // [temp.pre]/2, [class.mem.general]: a variable template in a class is a static data member.
  data_member_template [[=message{Severity::error, "non-static data member '{0:n}' cannot be declared as a template"}]],
  // [class.static.data]/5: an unnamed class cannot have a static data member.
  unnamed_class_static_data_member [[=message{Severity::error, "static data member '{0:n}' is not allowed in an unnamed class"}]],
  // [dcl.fct]/12: types cannot be defined in a function's return type.
  new_type_in_return_type [[=message{Severity::error, "types cannot be defined in a return type"}]],
  // [temp.names]/1: a variable template is named with its template arguments.
  variable_template_without_arguments [[=message{Severity::error, "use of variable template '{0:n}' requires template arguments"}]],
  virtual_union_member [[=message{Severity::error, "a union cannot have a virtual member function"}]],
  virtual_placeholder_return [[=message{Severity::error, "a virtual function cannot have a deduced return type"}]],
  pure_specifier [[=message{Severity::error, "a pure-specifier must be '= 0'"}]],
  abstract_object [[=message{Severity::error, "cannot form an object of abstract type {0:t}"}]],
  virtual_constraints [[=message{Severity::error, "a virtual function cannot have a requires clause"}]],
  nontemplated_constraints [[=message{Severity::error, "a non-templated function cannot have a requires clause"}]],
  destructor_unselected [[=message{Severity::error, "no prospective destructor of '{0:t}' has satisfied constraints"}]],
  destructor_ambiguous [[=message{Severity::error, "the destructor of '{0:t}' is ambiguous: more than one prospective destructor is eligible"}]],
  override_without_base [[=message{Severity::error, "'override' requires a matching virtual function in a base class"}]],
  duplicate_override [[=message{Severity::error, "duplicate 'override' specifier"}]],
  final_nonvirtual [[=message{Severity::error, "'final' is only allowed on a virtual member function"}]],
  duplicate_final [[=message{Severity::error, "duplicate 'final' specifier"}]],
  virtual_override_final [[=message{Severity::error, "cannot override a virtual function marked 'final'"}]],
  virtual_override_consteval [[=message{Severity::error, "a virtual function and its override must agree on 'consteval'"}]],
  virtual_override_return [[=message{Severity::error, "the return type differs from the overridden function (covariant returns are not supported yet)"}]],
  virtual_override_noexcept [[=message{Severity::error, "the overriding function must have a non-throwing exception specification"}]],
  virtual_destructor_noexcept [[=message{Severity::error, "the exception specification of the overriding destructor is not supported yet"}]],
  virtual_unusable_destructor [[=message{Severity::error, "the overriding destructor or a subobject destructor is unusable or unsupported"}]],
  ref_qualified_operator_candidates [[=message{Severity::error, "ranking a ref-qualified member operator against a nonmember operator is not supported yet"}]],
  virtual_ref_call [[=message{Severity::error, "a call involving a ref-qualified virtual function is not supported yet"}]],
  virtual_layout [[=message{Severity::error, "object layout requiring virtual function support is not supported yet: {0:t}"}]],
  virtual_base_cast [[=message{Severity::error, "cannot cast from '{0:t}' to the derived class '{1:t}': it is a virtual base or a base of one"}]],
  virtual_definition [[=message{Severity::error, "an out-of-class definition of a virtual member function is not supported yet"}]],
  virtual_call [[=message{Severity::error, "a call to a virtual member function is not supported yet"}]],
  virtual_immediate_call [[=message{Severity::error, "an evaluated call to a consteval virtual member function is not supported yet"}]],
  qualified_constructor [[=message{Severity::error, "a constructor cannot have a cv- or ref-qualifier"}]],
  explicit_placement [[=message{Severity::error, "'explicit' is only allowed on a constructor or conversion function declaration within its class"}]],
  copy_list_explicit_constructor [[=message{Severity::error, "copy-list-initialization of '{0:t}' selects an explicit constructor"}]],
  constructor_namespace [[=message{Severity::error, "constructor definition is outside a namespace enclosing its class"}]],
  member_class_namespace [[=message{Severity::error, "definition of class '{0:n}' is outside a namespace enclosing its class"}]],
  // [temp.expl.spec]/2, [dcl.meaning.general]/2.3: a qualified explicit specialization.
  specialization_namespace [[=message{Severity::error, "explicit specialization of '{0:n}' is outside a namespace enclosing it"}]],
  no_member_declared [[=message{Severity::error, "'{1:t}' declares no member '{0:n}' with this type"}]],
  cv_on_non_member [[=message{Severity::error, "only a non-static member function can have a cv-qualifier"}]],
  // [dcl.fct]/6
  explicit_object_position [[=message{Severity::error, "an explicit object parameter is allowed only as the first parameter of a member function declaration"}]],
  explicit_object_specifier [[=message{Severity::error, "a member function with an explicit object parameter cannot be '{0:k}'"}]],
  explicit_object_qualifier [[=message{Severity::error, "a member function with an explicit object parameter cannot have a cv- or ref-qualifier"}]],
  bound_member_not_called [[=message{Severity::error, "a reference to the non-static member function '{0:n}' must be called"}]],
  // [temp]
  invalid_template_parameter_type [[=message{Severity::error, "a non-type template parameter must have a structural type"}]],
  concept_dependent_template_head [[=message{Severity::error, "a template template parameter cannot have a concept-dependent constraint"}]],
  template_args_mismatch [[=message{Severity::error, "the template arguments do not match the parameters of '{0:n}'"}]],
  template_argument_narrowing [[=message{Severity::error, "narrowing conversion of {0:i} from '{1:t}' to '{2:t}' in a template argument"}]],
  not_a_template [[=message{Severity::error, "'{0:n}' is not a template"}]],
  instantiation_depth [[=message{Severity::error, "template instantiations nest more than {0} deep"}]],
  nested_too_deeply [[=message{Severity::error, "nested too deeply to analyse: half of the stack is in use"}]],
  friend_template_default [[=message{Severity::error, "a friend class template declaration cannot give a default template argument"}]],
  friend_template_outer_constraint [[=message{Severity::error, "a friend function template declaration whose constraints name an enclosing template's parameter must be a definition"}]],
  friend_function_template_default [[=message{Severity::error, "a friend function template declaration that is not a definition cannot give a default template argument"}]],
  friend_template_head_not_supported [[=message{Severity::error, "comparing dependent parameter types in friend class template '{0:n}' is not supported yet"}]],
  default_not_last [[=message{Severity::error, "a template parameter after one with a default argument needs a default argument too"}]],
  default_redefined [[=message{Severity::error, "a template parameter's default argument is given again"}]],
  mutable_placement [[=message{Severity::error, "'mutable' requires a non-static data member of non-const, non-reference type"}]],
  member_of_function_type [[=message{Severity::error, "a data member cannot have function type '{0:t}'"}]],
  no_template_matches [[=message{Severity::error, "no template named '{0:n}' has this specialization"}]],
  specialization_exception_specification [[=message{Severity::error, "specialization of '{0:n}' has a different exception specification"}]],
  explicit_instantiation_specifier [[=message{Severity::error, "an explicit instantiation cannot be '{0:k}'"}]],
  explicit_instantiation_body [[=message{Severity::error, "an explicit instantiation cannot define its function"}]],
  explicit_instantiation_namespace [[=message{Severity::error, "explicit instantiation of '{0:n}' is outside a namespace enclosing it"}]],
  explicit_instantiation_class_template_id [[=message{Severity::error, "an explicit class instantiation needs a template-id"}]],
  ambiguous_specialization [[=message{Severity::error, "the specialization of '{0:n}' is ambiguous"}]],
  specialized_after_use [[=message{Severity::error, "'{0:n}' is explicitly specialized after its first use"}]],
  partial_same_as_primary [[=message{Severity::error, "the partial specialization of '{0:n}' has the primary template's own arguments"}]],
  partial_argument [[=message{Severity::error, "a specialized non-type argument of '{0:n}' must be a template parameter or not depend on one"}]],
  partial_argument_type [[=message{Severity::error, "the type of a specialized non-type argument of '{0:n}' depends on a parameter of the partial specialization"}]],
  ambiguous_partial [[=message{Severity::error, "more than one partial specialization of '{0:n}' matches, and none is more specialized"}]],
  partial_not_more_specialized [[=message{Severity::error, "the partial specialization of '{0:n}' is not more specialized than its primary template"}]],
  partial_not_deducible [[=message{Severity::error, "a parameter of the partial specialization of '{0:n}' cannot be deduced from its arguments"}]],
  specialization_needs_arguments [[=message{Severity::error, "the explicit specialization of '{0:n}' needs template arguments"}]],
  member_of_explicit_specialization [[=message{Severity::error, "a member of the explicit specialization '{0:n}' is defined without 'template<>'"}]],
  pack_length_mismatch [[=message{Severity::error, "the packs of an expansion have different lengths"}]],
  not_a_pack [[=message{Severity::error, "'{0:n}' is not a parameter pack"}]],
  unexpanded_pack [[=message{Severity::error, "the parameter pack '{0:n}' is used without '...'"}]],
  expansion_without_pack [[=message{Severity::error, "the pattern of a pack expansion names no parameter pack"}]],
  mem_initializer_expansion_not_base_pack [[=message{Severity::error, "a mem-initializer followed by '...' must name a pack of base classes"}]],
  empty_fold [[=message{Severity::error, "a fold over an empty pack needs an initial value for this operator"}]],
  pack_not_last [[=message{Severity::error, "a template parameter pack is followed by a parameter that is neither deduced nor defaulted"}]],
  pack_index_range [[=message{Severity::error, "pack index {0} is out of range for a pack of {1} elements"}]],
  pack_index_not_constant [[=message{Severity::error, "a pack index must be a non-negative integral constant expression"}]],
  member_named_as_class [[=message{Severity::error, "a member type cannot have the name of its class '{0:n}'"}]],
  trait_not_applicable [[=message{Severity::error, "this type trait does not apply to '{0:t}'"}]],
  mixed_concept_fold_packs [[=message{Severity::error, "a concept parameter pack fold cannot expand other kinds of packs"}]],
  constraint_not_bool [[=message{Severity::error, "an atomic constraint must be of type bool, not '{0:t}'"}]],
  constraint_not_constant [[=message{Severity::error, "an atomic constraint is not a constant expression: {0:r}"}]],
  constraints_not_satisfied [[=message{Severity::error, "the constraints of '{0:n}' are not satisfied"}]],
  not_a_concept [[=message{Severity::error, "'{0:n}' is not a concept"}]],
  not_a_type_concept [[=message{Severity::error, "'{0:n}' is not a type concept"}]],
  concept_constrained [[=message{Severity::error, "the concept '{0:n}' cannot have associated constraints"}]],
  bit_cast_object [[=message{Severity::error, "'__builtin_bit_cast' requires an object type, but this operand has type '{0:t}'"}]],
  bit_cast_array_result [[=message{Severity::error, "'__builtin_bit_cast' cannot produce a value of array type '{0:t}'"}]],
  bit_cast_incomplete [[=message{Severity::error, "'__builtin_bit_cast' requires a complete operand type, but '{0:t}' is incomplete"}]],
  bit_cast_nontrivial [[=message{Severity::error, "'__builtin_bit_cast' requires a trivially copyable type, but '{0:t}' is not"}]],
  bit_cast_size [[=message{Severity::error, "'__builtin_bit_cast' requires equal sizes, but '{0:t}' and '{1:t}' have sizes {2} and {3}"}]],
  convertvector_unsupported [[=message{Severity::error, "'__builtin_convertvector' needs GNU vector types, which ycxx lacks (#2800); '{0:t}' is not one"}]],
  offsetof_type [[=message{Severity::error, "offsetof requires a complete class type, but '{0:t}' is not one"}]],
  offsetof_member [[=message{Severity::error, "offsetof requires a direct non-static data member named '{0:n}' in '{1:t}'"}]],
  offsetof_bit_field [[=message{Severity::error, "offsetof cannot be applied to a bit-field"}]],
  offsetof_layout [[=message{Severity::error, "offsetof requires an ordinary standard-layout class with supported layout; '{0:t}' is not one"}]],
  // A GNU built-in function the SDK's or libycxx's headers use and ycxx does not have yet
  // (docs/EXTENSIONS.md), named where lookup finds nothing else.
  builtin_unsupported [[=message{Severity::error, "built-in function '{0:n}' is not supported yet"}]],
  builtin_addressof_pack [[=message{Severity::error, "'__builtin_addressof' cannot use a pack expansion in GCC compatibility mode"}]],
  builtin_nan_string [[=message{Severity::error, "the argument of __builtin_nan must be a string literal spelling an integer"}]],
  builtin_overflow_operand [[=message{Severity::error, "checked integer builtin requires an operand of integral or unscoped enumeration type up to 64 bits, got '{0:t}'"}]],
  builtin_overflow_result [[=message{Severity::error, "checked integer builtin requires a pointer to a writable integer up to 64 bits other than 'bool', got '{0:t}'"}]],
  builtin_bit_unsigned_operand [[=message{Severity::error, "this GNU bit operation requires an unsigned integer operand but got '{0:t}'"}]],
  builtin_clear_padding_layout [[=message{Severity::error, "'__builtin_clear_padding' of '{0:t}' is not supported yet"}]],
  builtin_clear_padding_operand [[=message{Severity::error, "'__builtin_clear_padding' needs a pointer to a complete, non-const, trivially copyable type, not '{0:t}'"}]],
  builtin_launder_operand [[=message{Severity::error, "'__builtin_launder' requires a pointer to an object type, not '{0:t}'"}]],
  builtin_coro_promise_constant [[=message{Severity::error, "'__builtin_coro_promise' needs a constant alignment and a constant direction"}]],
  builtin_coro_promise_alignment [[=message{Severity::error, "'__builtin_coro_promise' needs an alignment that is a power of two"}]],
  coroutine_in_handler [[=message{Severity::error, "'{0:k}' cannot appear in an exception handler"}]],
  coroutine_unevaluated [[=message{Severity::error, "'{0:k}' cannot appear in an unevaluated operand"}]],
  coroutine_outside_function [[=message{Severity::error, "'{0:k}' can appear only in a function body"}]],
  coroutine_static_init [[=message{Severity::error, "'{0:k}' cannot appear in the initializer of a static or thread-local variable"}]],
  coroutine_variadic [[=message{Severity::error, "a coroutine cannot have a parameter list that ends in an ellipsis"}]],
  coroutine_constexpr [[=message{Severity::error, "a '{0:k}' function cannot be a coroutine"}]],
  coroutine_special [[=message{Severity::error, "a constructor or destructor cannot be a coroutine"}]],
  coroutine_main [[=message{Severity::error, "'main' cannot be a coroutine"}]],
  coroutine_deduced [[=message{Severity::error, "a function with a deduced return type cannot be a coroutine"}]],
  coroutine_return [[=message{Severity::error, "a coroutine cannot contain a return statement; use 'co_return'"}]],
  coroutine_traits_missing [[=message{Severity::error, "'std::coroutine_traits' is not declared; include <coroutine>"}]],
  coroutine_promise_missing [[=message{Severity::error, "'std::coroutine_traits<{0:t}, ...>' has no member type 'promise_type'"}]],
  coroutine_promise_not_class [[=message{Severity::error, "the promise type '{0:t}' is not a class type"}]],
  coroutine_handle_missing [[=message{Severity::error, "'std::coroutine_handle' is not declared; include <coroutine>"}]],
  coroutine_await_suspend [[=message{Severity::error, "'await_suspend' returns '{0:t}', not void, bool or a 'std::coroutine_handle'"}]],
  coroutine_return_both [[=message{Severity::error, "the promise type '{0:t}' declares both 'return_value' and 'return_void'"}]],
  coroutine_final_throwing [[=message{Severity::error, "'co_await promise.final_suspend()' must not be potentially-throwing"}]],
  coroutine_deallocation [[=message{Severity::error, "the promise type '{0:t}' has no usual deallocation function"}]],
  coroutine_allocation_throwing [[=message{Severity::error, "'{0:t}' declares 'get_return_object_on_allocation_failure': the coroutine's 'operator new' must be non-throwing"}]],
  coroutine_nothrow_missing [[=message{Severity::error, "'std::nothrow' is not declared; include <new> to use 'get_return_object_on_allocation_failure'"}]],
  builtin_bit_signed_operand [[=message{Severity::error, "this GNU bit operation requires a signed integer operand but got '{0:t}'"}]],
  builtin_fp_classify_operand [[=message{Severity::error, "floating-point classification requires an operand of floating-point type but got '{0:t}'"}]],
  builtin_fp_compare_operands [[=message{Severity::error, "floating-point comparison requires an operand of floating-point type but got '{0:t}' and '{1:t}'"}]],
  builtin_allocation_not_replaceable [[=message{Severity::error, "call to '{0:n}' does not select a replaceable global allocation function"}]],
  builtin_bit_fallback [[=message{Severity::error, "the fallback argument of a GNU bit count requires an 'int' after integral promotion but got '{0:t}'"}]],
  builtin_atomic_target [[=message{Severity::error, "GNU atomics are not supported on this target"}]],
  builtin_atomic_pointer [[=message{Severity::error, "this GNU atomic requires a pointer to a naturally aligned integer, enumeration or pointer of a native width"}]],
  builtin_atomic_pointer_bitwise [[=message{Severity::error, "this GNU atomic bitwise operation requires an integer or enumeration object, got '{0:t}'"}]],
  builtin_atomic_const [[=message{Severity::error, "this GNU atomic requires a writable object"}]],
  builtin_atomic_expected [[=message{Severity::error, "compare-exchange requires an expected pointer to unqualified '{0:t}'"}]],
  builtin_atomic_order [[=message{Severity::error, "invalid GNU atomic memory order for this operation"}]],
  builtin_frame_level [[=message{Severity::error, "the level of '{0:n}' must be a constant expression"}]],
  builtin_frame_level_range [[=message{Severity::error, "the level {1} of '{0:n}' is outside the valid range [0, 65535]"}]],
  builtin_atomic_failure_order [[=message{Severity::error, "invalid GNU atomic compare-exchange failure order"}]],
  builtin_atomic_lock_free [[=message{Severity::error, "this GNU lock-free query requires size 3 or a native atomic width and a constant null alignment argument"}]],
  va_start_context [[=message{Severity::error, "va_start requires an enclosing variadic function"}]],
  va_list_operand [[=message{Severity::error, "expected a mutable va_list cursor, got '{0:t}'"}]],
  va_arg_type [[=message{Severity::error, "va_arg type '{0:t}' is outside the supported x86-64 System V integer, pointer and double subset"}]],
  friend_c_linkage [[=message{Severity::error, "C-linkage friend function definitions are not supported yet"}]],
  trivial_copyability_dependent [[=message{Severity::error, "dependent operands of '__is_trivially_copyable' are not supported yet"}]],
  trivial_copyability_incomplete [[=message{Severity::error, "incomplete class type '{0:t}' cannot be queried by '__is_trivially_copyable'"}]],
  trivial_copyability_unsupported [[=message{Severity::error, "trivial copyability of '{0:t}' is not supported yet"}]],
  constructibility_dependent [[=message{Severity::error, "dependent operands of '{0:n}' are not supported yet"}]],
  constructibility_incomplete [[=message{Severity::error, "incomplete type '{0:t}' cannot be queried by '{1:n}'"}]],
  constructibility_unsupported [[=message{Severity::error, "constructibility of '{0:t}' with these argument types is not supported yet"}]],
  constructibility_pack [[=message{Severity::error, "pack expansions in '{0:n}' are not supported yet"}]],
  class_alignment_not_constant [[=message{Severity::error, "a class alignment requires an integral constant expression or a type"}]],
  class_alignment_invalid [[=message{Severity::error, "a class alignment must be zero or a positive power of two"}]],
  class_alignment_unsupported [[=message{Severity::error, "class alignment greater than 128 bytes is not supported yet"}]],
  gnu_alignment_invalid [[=message{Severity::error, "the requested alignment must be a positive power of two"}]],
  class_alignment_weak [[=message{Severity::error, "the requested alignment is weaker than the class's natural alignment"}]],
  class_alignment_mismatch [[=message{Severity::error, "the class is redeclared with a different alignment requirement"}]],
  class_alignment_missing [[=message{Severity::error, "the class definition must specify alignment when a declaration specifies it"}]],
  class_alignment_zero [[=message{Severity::warning, "a zero class alignment is not a positive power of two", lex::Warning::attributes}]],
  class_alignment_ignored [[=message{Severity::warning, "class alignment is ignored after the class is defined", lex::Warning::attributes}]],
  post_definition_layout_attribute [[=message{Severity::error, "layout- or ABI-affecting attributes after a class or enum definition are not supported yet"}]],
  class_alignment_uncertain_layout [[=message{Severity::error, "class alignment depends on attributes or packing whose layout is not supported yet"}]],
  field_alignment_not_constant [[=message{Severity::error, "a member alignment requires an integral constant expression or a type"}]],
  field_alignment_invalid [[=message{Severity::error, "a member alignment must be zero or a positive power of two"}]],
  field_alignment_unsupported [[=message{Severity::error, "member alignment greater than 16 bytes is not supported yet"}]],
  field_alignment_weak [[=message{Severity::error, "the requested alignment is weaker than the member type's natural alignment"}]],
  constructibility_target_pack [[=message{Severity::error, "a pack expansion as the target of '{0:n}' is not supported yet"}]],
  constructibility_substitution [[=message{Severity::error, "substitution of the operand type '{0:t}' in '{1:n}' failed"}]],
  recursive_default_member_initializer [[=message{Severity::error, "default member initializer for '{0:n}' would use itself"}]],
  default_member_initializer_before_enclosing [[=message{Severity::error, "default member initializer for '{0:n}' is needed before the end of its enclosing class"}]],
  default_member_initializer_cleanup [[=message{Severity::error, "default member initializer requiring cleanup is not supported yet"}]],
  aggregate_default_unwind [[=message{Severity::error, "aggregate default initializer requires supported nonthrowing runtime operations"}]],
  nothrow_constructibility_unsupported [[=message{Severity::error, "'__is_nothrow_constructible' for '{0:t}' with these argument types is not supported yet"}]],
  trivial_constructibility_unsupported [[=message{Severity::error, "'__is_trivially_constructible' for '{0:t}' with these argument types is not supported yet"}]],
  assignability_dependent [[=message{Severity::error, "dependent operands of '{0:n}' are not supported yet"}]],
  assignability_unsupported [[=message{Severity::error, "'{0:n}' for '{1:t}' and '{2:t}' is not supported yet"}]],
  convertibility_dependent [[=message{Severity::error, "dependent operands of '{0:n}' are not supported yet"}]],
  convertibility_unsupported [[=message{Severity::error, "'{0:n}' for '{1:t}' and '{2:t}' is not supported yet"}]],
  base_of_dependent [[=message{Severity::error, "dependent operands of '__is_base_of' are not supported yet"}]],
  base_of_incomplete [[=message{Severity::error, "incomplete derived class type '{0:t}' cannot be queried by '__is_base_of'"}]],
  base_of_unsupported [[=message{Severity::error, "'__is_base_of' for '{0:t}' and '{1:t}' is not supported yet"}]],
  class_relation_dependent [[=message{Severity::error, "dependent operands of '{0:n}' are not supported yet"}]],
  class_relation_incomplete [[=message{Severity::error, "incomplete type '{0:t}' cannot be queried by '{1:n}'"}]],
  class_relation_unsupported [[=message{Severity::error, "'{0:n}' for '{1:t}' and '{2:t}' is not supported yet"}]],
  empty_incomplete [[=message{Severity::error, "incomplete class type '{0:t}' cannot be queried by '__is_empty'"}]],
  empty_unsupported [[=message{Severity::error, "'__is_empty' for '{0:t}' is not supported yet"}]],
  convertibility_incomplete [[=message{Severity::error, "incomplete type '{0:t}' cannot be queried by '{1:n}'"}]],
  destructibility_dependent [[=message{Severity::error, "dependent operands of '{0:n}' are not supported yet"}]],
  destructibility_incomplete [[=message{Severity::error, "incomplete class type '{0:t}' cannot be queried by '{1:n}'"}]],
  destructibility_unsupported [[=message{Severity::error, "'{0:n}' for '{1:t}' is not supported yet"}]],
  annotation_invalid_type [[=message{Severity::error, "an annotation requires a structural constant value"}]],
  annotation_not_supported [[=message{Severity::error, "this declaration annotation is not supported yet"}]],
  annotation_mixed_list [[=message{Severity::error, "annotations and ordinary attributes require separate attribute-specifiers"}]],
  exceptions_disabled [[=message{Severity::error, "cannot use '{0:k}' with exceptions disabled by '-fno-exceptions'"}]],
  rtti_disabled [[=message{Severity::error, "cannot use '{0:k}' with RTTI disabled by '-fno-rtti'"}]],
  typeid_requires_typeinfo [[=message{Severity::error, "'typeid' yields 'std::type_info', which is not declared; include <typeinfo>"}]],
  typeid_type_not_supported [[=message{Severity::error, "'typeid' of '{0:t}' is not supported yet"}]],
  namespace_asm_directive [[=message{Severity::error, "namespace-scope constant asm requires one '.hidden SYMBOL' directive"}]],
  // A trait operand uses the ordinary incomplete-type message and stays an error in substitution.
  virtual_class_trait_incomplete [[=message{Severity::error, "'{0:t}' is an incomplete type"}]],
  standard_layout_incomplete [[=message{Severity::error, "incomplete type '{0:t}' cannot be queried by '__is_standard_layout'"}]],
  standard_layout_unsupported [[=message{Severity::error, "'__is_standard_layout' for '{0:t}' is not supported yet"}]],
  implicit_lifetime_incomplete [[=message{Severity::error, "incomplete type '{0:t}' cannot be queried by '__builtin_is_implicit_lifetime'"}]],
  implicit_lifetime_unsupported [[=message{Severity::error, "'__builtin_is_implicit_lifetime' for '{0:t}' is not supported yet"}]],
  unique_object_representations_incomplete [[=message{Severity::error, "incomplete type '{0:t}' cannot be queried by '__has_unique_object_representations'"}]],
  unique_object_representations_unsupported [[=message{Severity::error, "'__has_unique_object_representations' for '{0:t}' is not supported yet"}]],
  trivial_or_pod_incomplete [[=message{Severity::error, "incomplete type '{0:t}' cannot be queried by '{1:n}'"}]],
  trivial_or_pod_unsupported [[=message{Severity::error, "'{1:n}' for '{0:t}' is not supported yet"}]],
  builtin_nansl_string [[=message{Severity::error, "the supported form of '__builtin_nansl' requires an empty ordinary string literal"}]],

  // Attached notes, never emitted as standalone errors.
  candidate_deduction_argument [[=message{Severity::error, "candidate '{0:n}': template arguments could not be deduced from argument {1} of type '{2:t}'"}]],
  candidate_deduction_untyped_argument [[=message{Severity::error, "candidate '{0:n}': template arguments could not be deduced from argument {1}"}]],
  candidate_deduction_conflict [[=message{Severity::error, "candidate '{0:n}': argument {1} deduces '{2:t}', conflicting with '{3:t}' for the same template parameter"}]],
  candidate_deduction_object [[=message{Severity::error, "candidate '{0:n}': template arguments could not be deduced from the object expression"}]],
  candidate_deduction_object_conflict [[=message{Severity::error, "candidate '{0:n}': the object deduces both '{1:t}' and '{2:t}' for the same template parameter"}]],
  candidate_deduction_allocation_size [[=message{Severity::error, "candidate '{0:n}': template arguments could not be deduced from the implicit allocation size"}]],
  candidate_allocation_size_conversion [[=message{Severity::error, "candidate '{0:n}': the implicit allocation size cannot convert from '{1:t}' to '{2:t}'"}]],
  guide_explicit_copy [[=message{Severity::error, "candidate '{0:n}' is explicit and cannot be used in copy-initialization"}]],
  guide_explicit_substitution [[=message{Severity::error, "candidate '{0:n}': the deduced template arguments could not be substituted into the explicit specifier"}]],
  guide_explicit_selected [[=message{Severity::error, "this explicit deduction guide was selected"}]],
  guide_deduction_help [[=message{Severity::error, "pass arguments accepted by a deduction guide, or write the template arguments explicitly if you know the intended type"}]],
  guide_direct_list_help [[=message{Severity::error, "to allow an explicit deduction guide, use direct-list-initialization by removing '='"}]],
  candidate_viable [[=message{Severity::error, "viable candidate: '{0:n}' has type '{1:t}'"}]],
  candidate_deduction [[=message{Severity::error, "candidate '{0:n}': template argument deduction failed"}]],
  candidate_substitution [[=message{Severity::error, "candidate '{0:n}': substituting the template arguments produced an invalid signature"}]],
  candidate_constraints [[=message{Severity::error, "candidate '{0:n}' has unsatisfied constraints"}]],
  candidate_too_few [[=message{Severity::error, "candidate '{0:n}' requires at least {1} arguments, but the call supplies {2}"}]],
  candidate_too_many [[=message{Severity::error, "candidate '{0:n}' accepts at most {1} arguments, but the call supplies {2}"}]],
  candidate_object [[=message{Severity::error, "candidate '{0:n}' cannot be called on this object"}]],
  candidate_conversion [[=message{Severity::error, "candidate '{0:n}': argument {1} of type '{2:t}' cannot convert to '{3:t}'"}]],
  candidate_list_conversion [[=message{Severity::error, "candidate '{0:n}': initializer list for argument {1} cannot initialize '{2:t}'"}]],
  candidate_ambiguity [[=message{Severity::error, "no viable candidate is better than every other candidate"}]],
  candidate_omitted [[=message{Severity::error, "{0} more candidates omitted"}]],
  concept_failed [[=message{Severity::error, "constraint '{1:n}<{0:t}>' is not satisfied"}]],
  requirement_operator [[=message{Severity::error, "operator '{0:k}' cannot be used with '{1:t}' and '{2:t}'"}]],
  requirement_help [[=message{Severity::error, "pass a type that satisfies the constraint, or provide the required operation if it makes sense for this type"}]],
  requirement_failed [[=message{Severity::error, "this requirement could not be satisfied with the deduced template arguments"}]],
  constraint_false [[=message{Severity::error, "this constraint evaluated to false"}]],
  instantiated_here [[=message{Severity::error, "instantiation of '{0:n}' required here"}]],
  instantiation_sites_omitted [[=message{Severity::error, "{0} intermediate instantiation sites omitted"}]],
  constant_failure_location [[=message{Severity::error, "constant evaluation failed here"}]],
  constraint_integer_binding [[=message{Severity::error, "this specialization supplies {0:n} = {1:i}"}]],

  // [dcl.attr.unused]
  unused_label [[=message{Severity::warning, "unused label '{0:n}'", lex::Warning::unused_label}]],
  unused_local [[=message{Severity::warning, "unused variable '{0:n}'", lex::Warning::unused_variable}]],

  // Help attached to the floating-point range warnings.
  float_overflow_help [[=message{Severity::error, "use a smaller magnitude, or express infinity explicitly if that is your intended value"}]],
  float_underflow_help [[=message{Severity::error, "use a larger magnitude if the value must stay nonzero, or spell zero directly if that is what you intend"}]],

  template_argument_extra [[=message{Severity::error, "template '{0:n}' accepts at most {1} arguments, but {2} were supplied"}]],
  template_argument_missing [[=message{Severity::error, "template '{0:n}' requires an argument for parameter {1}"}]],
  template_argument_needs_type [[=message{Severity::error, "argument {1} to template '{0:n}' must be a type"}]],
  template_argument_needs_value [[=message{Severity::error, "argument {1} to template '{0:n}' must be a constant value"}]],
  template_argument_needs_template [[=message{Severity::error, "argument {1} to template '{0:n}' must name a template"}]],
  template_argument_head [[=message{Severity::error, "the template supplied as argument {1} to '{0:n}' has incompatible parameters or constraints"}]],
  template_argument_value [[=message{Severity::error, "the value supplied as argument {1} to '{0:n}' cannot be bound to parameter {2}"}]],
  template_argument_conversion [[=message{Severity::error, "argument {1} to template '{0:n}' cannot be converted from '{2:t}' to a constant expression of type '{3:t}'"}]],
  template_argument_declared [[=message{Severity::error, "template '{0:n}' is declared here"}]],
  template_argument_parameter [[=message{Severity::error, "the selected declaration of '{1:n}' names parameter {0} '{2:n}'"}]],
  template_argument_value_help [[=message{Severity::error, "replace this argument with a constant expression that satisfies the parameter's declaration"}]],
  template_argument_typed_value_help [[=message{Severity::error, "supply a constant template argument for parameter type '{0:t}'"}]],
  template_argument_head_missing [[=message{Severity::error, "template '{0:n}' needs an argument for parameter {1}, but the receiving parameter does not supply one"}]],
  template_argument_head_extra [[=message{Severity::error, "template '{0:n}' has no parameter for argument {1} supplied by the receiving parameter"}]],
  template_argument_head_kind [[=message{Severity::error, "template '{0:n}' takes {2:n} at parameter {1}, but the receiving parameter supplies {3:n}"}]],
  template_argument_head_help [[=message{Severity::error, "supply a template that accepts the argument list declared in '{0:n}'"}]],
  conflicting_object_type [[=message{Severity::error, "'{0:n}' has type '{1:n}' here and type '{2:n}' in its earlier declaration"}]],
  conflicting_function_return [[=message{Severity::error, "'{0:n}' returns '{1:n}' here and '{2:n}' in its earlier declaration"}]],
  conflicting_alias_type [[=message{Severity::error, "'{0:n}' aliases '{1:n}' here and '{2:n}' in its earlier declaration"}]],
  conflicting_object_type_unspelled [[=message{Severity::error, "'{0:n}' has a different type from its earlier declaration"}]],
  conflicting_function_return_unspelled [[=message{Severity::error, "'{0:n}' has a different return type from its earlier declaration"}]],
  conflicting_alias_type_unspelled [[=message{Severity::error, "'{0:n}' names a different type from its earlier declaration"}]],
  earlier_declaration [[=message{Severity::error, "the earlier declaration is here"}]],
  conflicting_type_help [[=message{Severity::error, "match the earlier declaration's type or use a different name"}]],
  conflicting_return_help [[=message{Severity::error, "use the same return type on both declarations of this function"}]],
  openmp_ignored_suffix_help [[=message{Severity::error, "remove the ignored tokens from the directive"}]],
  openmp_aligned_item_type [[=message{Severity::error, "'{0:n}' has type '{1:t}'. OpenMP 'aligned' requires a pointer or array"}]],
  openmp_aligned_repeat [[=message{Severity::error, "'{0:n}' appears more than once in OpenMP 'aligned' clauses"}]],
  openmp_aligned_value [[=message{Severity::error, "YCXX expects a positive decimal integer literal after ':' in OpenMP 'aligned'"}]],
  openmp_aligned_first [[=message{Severity::error, "the first alignment for '{0:n}' is here"}]],
  openmp_aligned_item_help [[=message{Severity::error, "name an aligned array or a pointer to aligned data"}]],
  openmp_aligned_repeat_help [[=message{Severity::error, "keep one 'aligned' item for this variable"}]],
  openmp_aligned_value_help [[=message{Severity::error, "write the intended alignment in bytes as a decimal integer from 1 to 2147483647"}]],
  constraint_false_integer_comparison [[=message{Severity::error, "this constraint evaluated to false with '{0:i} {1:k} {2:i}'"}]],
  immediate_runtime_argument [[=message{Severity::error, "call to runtime function '{0:n}' prevents compile-time evaluation"}]],
  immediate_runtime_argument_context [[=message{Severity::error, "this immediate call to '{0:n}' must be evaluated at compile time"}]],
  immediate_runtime_argument_help [[=message{Severity::error, "pass a constant argument to '{0:n}', or use a function that can accept runtime input"}]],
};

constexpr std::pair<std::string_view, std::string_view> diagnostic_reference(Diag d, bool insertion) {
  switch (d) {
    case Diag::openmp_aligned_item_type: return {"openmp.aligned.item_type", {}};
    case Diag::openmp_aligned_repeat: return {"openmp.aligned.repeat", {}};
    case Diag::openmp_aligned_value: return {"openmp.aligned.value", {}};
    case Diag::module_declaration_position: return {"module.declaration_position", "module.unit"};
    case Diag::module_repeated_declaration: return {"module.repeated_declaration", "module.unit"};
    case Diag::module_fragment_position: return {"module.fragment_position", "module.global.frag"};
    case Diag::module_global_text_gcc: return {"pp.global_module_text", "cpp.pre"};
    case Diag::module_import_unsupported: return {"module.import_unsupported", "module.import"};
    case Diag::module_import_cycle: return {"module.import_cycle", "module.import"};
    case Diag::module_namespace_inline_conflict: return {"module.namespace_inline_conflict", "namespace.def.general"};
    case Diag::module_import_position: return {"module.import_position", "module.import"};
    case Diag::module_partition_import_position: return {"module.partition_import_position", "module.import"};
    case Diag::module_self_import: return {"module.self_import", "module.import"};
    case Diag::module_implicit_import_unsupported: return {"module.implicit_import_unsupported", "module.unit"};
    case Diag::module_private_fragment_unsupported: return {"module.private_fragment_unsupported", "module.private.frag"};
    case Diag::module_export_position: return {"module.export_position", "module.interface"};
    case Diag::module_export_nested: return {"module.nested_export", "module.interface"};
    case Diag::module_export_internal: return {"module.export_internal", "module.interface"};
    case Diag::module_export_redeclaration: return {"module.export_redeclaration", "module.interface"};
    case Diag::module_export_after_unexported: return {"module.export_after_unexported", "module.interface"};
    case Diag::module_export_using_linkage: return {"module.export_using_linkage", "module.interface"};
    case Diag::module_attachment_conflict: return {"module.attachment_conflict", "basic.link"};
    case Diag::module_inline_exposure:
    case Diag::module_inline_exposure_clang:
    case Diag::module_inline_exposure_gcc: return {"module.inline_exposure", "basic.link"};
    case Diag::module_declaration_kind_unsupported: return {"module.declaration_kind_unsupported", "module.unit"};
    case Diag::module_main: return {"module.main", "basic.start.main"};
    case Diag::openmp_flush_extra_tokens:
    case Diag::openmp_taskyield_extra_tokens:
    case Diag::openmp_assume_extra_tokens: return {"openmp.ignored_suffix", {}};
    case Diag::undeclared: return {"sema.undeclared", {}};
    case Diag::no_viable_function:
    case Diag::no_viable_constructor: return {"overload.no_viable", "over.match.viable"};
    case Diag::ambiguous_call:
    case Diag::ambiguous_constructor: return {"overload.ambiguous", "over.match.best.general"};
    case Diag::not_constant:
    case Diag::immediate_runtime_argument: return {"constant.not_constant", "expr.const"};
    case Diag::static_assert_failed:
    case Diag::static_assert_failed_message: return {"constant.static_assert_failed", "dcl.pre"};
    case Diag::constraints_not_satisfied: return {"constraint.unsatisfied", "temp.constr"};
    case Diag::template_argument_extra:
    case Diag::template_argument_missing: return {"template.argument_count", "temp.arg.general"};
    case Diag::template_argument_needs_type: return {"template.argument_kind", "temp.arg.type"};
    case Diag::template_argument_needs_value: return {"template.argument_kind", "temp.arg.nontype"};
    case Diag::template_argument_needs_template: return {"template.argument_kind", "temp.arg.template"};
    case Diag::template_argument_head:
    case Diag::template_argument_head_missing:
    case Diag::template_argument_head_extra:
    case Diag::template_argument_head_kind: return {"template.argument_compatibility", "temp.arg.template"};
    case Diag::template_argument_value:
    case Diag::template_argument_conversion: return {"template.argument_conversion", "temp.arg.nontype"};
    case Diag::class_deduction_failed: return {"ctad.no_viable_guide", "over.match.class.deduct"};
    case Diag::class_deduction_ambiguous: return {"ctad.ambiguous_guide", "over.match.best.general"};
    case Diag::class_deduction_explicit: return {"ctad.explicit_guide", "over.match.list"};
    case Diag::float_literal_out_of_range: return {"literal.float_overflow", "lex.fcon"};
    case Diag::float_literal_underflow_gcc:
    case Diag::float_literal_underflow_clang: return {"literal.float_underflow", "lex.fcon"};
    case Diag::bit_field_excess_width:
    case Diag::bit_field_truncated_width: return {"sema.bit_field_excess_width", "class.bit"};
    case Diag::conflicting_object_type:
    case Diag::conflicting_object_type_unspelled: return {"sema.conflicting_object_type", "basic.link"};
    case Diag::conflicting_function_return:
    case Diag::conflicting_function_return_unspelled: return {"sema.conflicting_function_return", "over.load"};
    case Diag::conflicting_alias_type:
    case Diag::conflicting_alias_type_unspelled: return {"sema.conflicting_alias_type", "dcl.typedef"};
    case Diag::expected_token:
      if (insertion) return {"syntax.missing_class_semicolon", "dcl.pre"};
      break;
    default: break;
  }
  return {};
}

// A `{N:r}` argument: why an evaluation was not constant. 0 is an expression the front end
// cannot turn into L1 yet; otherwise the interpreter's reason plus one, and its argument above.
constexpr std::uint64_t reason_arg(const interp::Failure& f) {
  return (f.arg << 8) | (std::uint64_t(std::to_underlying(f.reason)) + 1);
}
inline constexpr std::uint64_t reason_unsupported = 0;
// Whether an expression that was not constant has run-time code: the front end made its IR, and
// the evaluation stopped at what it does not or may not evaluate, not at one of its own limits or
// an internal error. An initializer the interpreter cannot evaluate yet (a class temporary) is
// then taken to be dynamic, even where a full evaluator would find it constant.
constexpr bool has_runtime_code(std::uint64_t raw) {
  if (raw == reason_unsupported) return false;
  using enum interp::Reason;
  interp::Reason r = interp::Reason(std::uint8_t((raw & 0xff) - 1));
  return r != ill_formed && r != step_limit && r != depth_limit;
}

inline std::string spell_reason(std::uint64_t raw) {
  if (raw == reason_unsupported) return "the expression cannot be evaluated yet";
  return interp::message({interp::Reason(std::uint8_t((raw & 0xff) - 1)), raw >> 8, {}});
}

inline constexpr std::uint32_t sema_diag_base = 0x2000;

constexpr engine::DiagId diag_id(Diag d) { return engine::DiagId(sema_diag_base + std::to_underlying(d)); }

consteval auto diag_enumerators() { return std::define_static_array(std::meta::enumerators_of(^^Diag)); }

// The kind of a DiagId in sema's range.
constexpr std::optional<Diag> sema_diag_of(engine::DiagId id) {
  std::uint32_t v = std::to_underlying(id);
  std::optional<Diag> r;
  template for (constexpr auto e : diag_enumerators()) {
    if (v == sema_diag_base + std::to_underlying([:e:])) r = [:e:];
  }
  return r;
}

constexpr message message_of(Diag d) {
  message m{};
  template for (constexpr auto e : diag_enumerators()) {
    if (d == [:e:]) m = std::meta::extract<message>(std::meta::annotations_of_with_type(e, ^^message)[0]);
  }
  return m;
}

inline bool no_errors(std::span<const engine::Diagnostic> diagnostics) {
  return std::ranges::none_of(diagnostics, [](const engine::Diagnostic& d) {
    const auto kind = sema_diag_of(d.id);
    return !kind || message_of(*kind).severity == Severity::error;
  });
}

// Whether a diagnostic is a limit of ycxx's rather than of the program: something not supported
// yet, or the instantiation depth. Where an error means "not satisfied" (a requirement, an atomic
// constraint, [temp.constr.atomic]/3) such a diagnostic stays an error, so a missing feature never
// silently picks another overload.
constexpr bool is_limit(engine::DiagId id) {
  auto d = sema_diag_of(id);
  if (!d) return false;
  if (*d == Diag::instantiation_depth) return true;
  message m = message_of(*d);
  return std::string_view(m.text).contains("not supported");
}
constexpr bool is_type_trait_failure(engine::DiagId id) {
  return id == diag_id(Diag::trivial_copyability_incomplete) || id == diag_id(Diag::trivial_copyability_unsupported) ||
         id == diag_id(Diag::constructibility_incomplete) || id == diag_id(Diag::constructibility_unsupported) ||
         id == diag_id(Diag::nothrow_constructibility_unsupported) ||
         id == diag_id(Diag::trivial_constructibility_unsupported) || id == diag_id(Diag::assignability_unsupported) ||
         id == diag_id(Diag::convertibility_unsupported) || id == diag_id(Diag::base_of_incomplete) ||
         id == diag_id(Diag::base_of_unsupported) || id == diag_id(Diag::class_relation_incomplete) ||
         id == diag_id(Diag::class_relation_unsupported) || id == diag_id(Diag::empty_incomplete) ||
         id == diag_id(Diag::empty_unsupported) || id == diag_id(Diag::convertibility_incomplete) ||
         id == diag_id(Diag::destructibility_incomplete) || id == diag_id(Diag::destructibility_unsupported) ||
         id == diag_id(Diag::virtual_class_trait_incomplete) || id == diag_id(Diag::standard_layout_incomplete) ||
         id == diag_id(Diag::standard_layout_unsupported) || id == diag_id(Diag::implicit_lifetime_incomplete) ||
         id == diag_id(Diag::implicit_lifetime_unsupported) ||
         id == diag_id(Diag::unique_object_representations_incomplete) ||
         id == diag_id(Diag::unique_object_representations_unsupported) ||
         id == diag_id(Diag::trivial_or_pod_incomplete) || id == diag_id(Diag::trivial_or_pod_unsupported);
}
// Whether a diagnostic stays an error where a substitution failure means "not satisfied": a limit
// of ycxx's, an atomic constraint that is not a `bool` constant ([temp.constr.atomic]/3), or a
// return-type-requirement that names no concept, ill-formed whatever the arguments. An incomplete
// operand outside a type trait's domain or a disabled language construct stays an error.
constexpr bool survives_substitution(engine::DiagId id) {
  return is_limit(id) || id == diag_id(Diag::constraint_not_bool) || id == diag_id(Diag::constraint_not_constant) ||
         id == diag_id(Diag::not_a_concept) || id == diag_id(Diag::not_a_type_concept) ||
         id == diag_id(Diag::exceptions_disabled) || id == diag_id(Diag::rtti_disabled) ||
         id == diag_id(Diag::trivial_copyability_incomplete) ||
         id == diag_id(Diag::constructibility_incomplete) || id == diag_id(Diag::base_of_incomplete) ||
         id == diag_id(Diag::class_relation_incomplete) || id == diag_id(Diag::empty_incomplete) ||
         id == diag_id(Diag::convertibility_incomplete) ||
         id == diag_id(Diag::destructibility_incomplete) || id == diag_id(Diag::virtual_class_trait_incomplete) ||
         id == diag_id(Diag::standard_layout_incomplete) || id == diag_id(Diag::implicit_lifetime_incomplete) ||
         id == diag_id(Diag::unique_object_representations_incomplete) || id == diag_id(Diag::trivial_or_pod_incomplete);
}

// Class deduction and ordinary overload selection fail for the same reason when neither
// finds a unique best candidate. The distinct codes only affect how the error is presented.
constexpr bool is_overload_ambiguity(engine::DiagId id) {
  return id == diag_id(Diag::ambiguous_call) || id == diag_id(Diag::class_deduction_ambiguous);
}

constexpr std::string_view diag_name(Diag d) {
  std::string_view r;
  template for (constexpr auto e : diag_enumerators()) {
    if (d == [:e:]) r = std::define_static_string(std::meta::identifier_of(e));
  }
  return r;
}

// Renders a message; `spell(kind, raw)` spells a `n` (name) or `t` (type) argument.
template <class Spell>
std::string render(Diag d, std::span<const std::uint64_t> args, Spell&& spell) {
  std::string_view t(message_of(d).text);
  std::string out;
  for (std::size_t i = 0; i < t.size(); ++i) {
    if (t[i] != '{' || i + 2 >= t.size()) {
      out += t[i];
      continue;
    }
    std::size_t close = t.find('}', i);
    std::string_view spec = t.substr(i + 1, close - i - 1);
    std::size_t n = std::size_t(spec[0] - '0');
    std::uint64_t v = n < args.size() ? args[n] : 0;
    char how = spec.size() > 2 ? spec[2] : 'd';
    if (how == 'k') out += lex::spelling(lex::Tk(v));
    else if (how == 'n' || how == 't' || how == 'c' || how == 'i' || how == 'r') out += spell(how, v);
    else out += std::format("{}", v);
    i = close;
  }
  return out;
}

}  // namespace ycxx::sema

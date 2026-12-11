"""Finite effect bounds compose across source inputs and survive policy-only edits."""

import json
import os
import pathlib
import platform
import resource
import signal
import subprocess
import sys
import tempfile
import textwrap

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "daemon"))
from runtime_dir import runtime_root


compiler, include = sys.argv[1:]
with tempfile.TemporaryDirectory() as directory:
    root = pathlib.Path(directory)

    def write(name, source):
        path = root / name
        path.write_text(textwrap.dedent(source))
        return path

    base = [compiler, "cxx", "-fcheck-policies", "-I", include]

    def invoke(args, error=None, env=None):
        result = subprocess.run(args, cwd=root, env=env, text=True, capture_output=True, timeout=60)
        if error is None:
            assert result.returncode == 0, (args, result.stderr)
        else:
            assert result.returncode == 1 and error in result.stderr, (args, result.stderr)
        return result.stderr

    def syntax(*sources, error=None):
        return invoke([*base, "--no-daemon", "-fsyntax-only", *sources], error)

    write("effects.hpp", """\
        #pragma once
        #include <ycxx/effects.hpp>
        namespace fx = ycxx::effects;
        namespace file { struct Read; struct Write; }
        namespace net { struct Read; }
        using Read = fx::set<file::Read>;
        using Write = fx::set<file::Write>;
        using Empty = fx::set<>;
        int adapter(int) noexcept;
        int step(int) noexcept;
        int run(int) noexcept;
    """)
    signature = syntax(write("bad_effect_signature.cpp", """\
        #include "effects.hpp"
        struct Payload {};
        [[=fx::contract<Empty>{}]] Payload publish(int);
    """), error="effect bound requires a non-variadic namespace function")
    assert "'publish' has type 'Payload (int)'" in signature, signature
    assert "help: attach the effect bound to a function with this signature shape" in signature, signature

    differences = syntax(write("multiple_effect_differences.cpp", """\
        #include "effects.hpp"
        using Allowed = fx::set<net::Read, file::Write, file::Read>;
        [[=fx::contract<Allowed>{}]] void dispatch();
        [[=fx::contract<Empty>{}]] void dispatch();
    """), error="conflicting effect bounds for a function 'dispatch'")
    assert "allows no uses for effect 'file::Read' (2 other effect differences omitted)" in differences, differences
    assert "previous declaration requires verification and allows unlimited uses for effect 'file::Read'" in differences, differences

    metadata = """\
        #include "effects.hpp"
        using Adapter = fx::policy<fx::trusted<decltype(&adapter), &adapter, Read>>;
        using Pipeline = fx::policy<fx::bound<decltype(&step), &step, Read>,
                                    fx::bound<decltype(&run), &run, Read>>;
        using Active = fx::use_policy<fx::policy<Pipeline, Adapter>, Pipeline>;
    """
    rules = write("rules.cpp", metadata)
    provider_source = """\
        #include "effects.hpp"
        int adapter(int n) noexcept { return n + 4; }
        int step(int n) noexcept { return adapter(n); }
    """
    provider = write("provider.cpp", provider_source)
    caller = write("caller.cpp", """\
        #include "effects.hpp"
        int run(int n) noexcept {
          if (n > 0) return run(n - 1);
          return step(n);
        }
        int main() { return run(2) != 4; }
    """)
    sources = (rules, provider, caller)
    syntax(*sources)
    syntax(caller, provider, rules)
    annotations = write("annotations.cpp", """\
        #include "effects.hpp"
        using Alias = file::Read;
        using TrustedRead = fx::trusted_contract<fx::set<file::Read, Alias>>;
        using CheckedRead = fx::contract<Read>;
        [[=TrustedRead{}]] int adapter(int) noexcept;
        [[=CheckedRead{}]] int step(int) noexcept;
        [[=CheckedRead{}]] int run(int) noexcept;
    """)
    syntax(annotations, provider, caller)
    syntax(*sources, annotations)
    direct_annotations = write("direct_annotations.cpp", """\
        #include "effects.hpp"
        [[=fx::trusted_contract<fx::set<file::Read, file::Read>>{}]] int adapter(int) noexcept;
        [[=fx::contract<Read>{}]] int step(int) noexcept;
        [[=fx::contract<Read>{}]] int run(int) noexcept;
    """)
    syntax(*sources, direct_annotations)
    syntax(rules, caller, error="cannot verify the effect contract for 'step' because the checked inputs have no supported definition")
    narrower = write("narrower.cpp", metadata.replace("&run, Read", "&run, Empty"))
    syntax(narrower, provider, caller, error="'step' may use effect")
    wrong_domain = write("wrong_domain.cpp", metadata.replace("&run, Read", "&run, fx::set<net::Read>"))
    wrong_effect = "'step' may use effect 'file::Read', which the caller's contract does not allow"
    different_domain = syntax(wrong_domain, provider, caller, error=wrong_effect)
    assert "the called function's contract permits 'file::Read'" in different_domain, different_domain
    assert "or allow the effect named by the callee's contract" in different_domain, different_domain
    # Each target checks the bodies in its own semantic world (#1991).
    for checked in ("--target=arm64-apple-darwin", "--target=x86_64-linux-gnu", "--target=aarch64-unknown-linux-gnu"):
        invoke([*base, "--no-daemon", checked, "-fsyntax-only", *sources])
        invoke([*base, "--no-daemon", checked, "-fsyntax-only", narrower, provider, caller],
               error="'step' may use effect")
    conflicting = write("conflicting.cpp", """\
        #include "effects.hpp"
        using CheckedRead = fx::contract<fx::set<net::Read>>;
        [[=CheckedRead{}]] int run(int) noexcept;
    """)
    diagnostic = syntax(*sources, conflicting, error="conflicting effect bounds for a function")
    assert f"{conflicting}:3:" in diagnostic and f"{rules}:3:" in diagnostic, diagnostic
    assert "allows no uses for effect 'file::Read'" in diagnostic, diagnostic
    assert "allows unlimited uses for effect 'file::Read'" in diagnostic, diagnostic
    trust_conflict = write("trust_conflict.cpp", """\
        #include "effects.hpp"
        using CheckedRead = fx::contract<Read>;
        [[=CheckedRead{}]] int adapter(int) noexcept;
    """)
    diagnostic = syntax(*sources, trust_conflict, error="conflicting effect bounds for a function")
    assert "this declaration requires verification" in diagnostic, diagnostic
    assert "previous declaration trusts the bound" in diagnostic, diagnostic
    syntax(write("bad_tag.cpp", metadata.replace("&run, Read", "&run, fx::set<int>")), provider, caller,
           error="effect bound requires ycxx::effects::set of unqualified class or enum tags")
    syntax(*sources, write("labeled.cpp", """\
        #include "effects.hpp"
        int adapter(int) noexcept asm("different_adapter");
    """), error="effect bound does not support functions with an assembly label")

    template = """\
        #include "effects.hpp"
        DECLARATIONS
        using CheckedEmpty = fx::contract<Empty>;
        [[=CheckedEmpty{}]] int check() noexcept { BODY }
    """
    for name, declarations, body, error in (
        ("unknown", "int unknown() noexcept;", "return unknown();", "cannot verify the effects of 'unknown' because it has no effect contract"),
        ("indirect", "int unknown() noexcept;", "auto f = &unknown; return f();", "indirect call has no verified effect bound"),
        ("constructor", "struct T { T(); };", "T local; return 0;", "local object initialization or cleanup"),
        ("volatile", "volatile int status;", "return status;", "volatile access is outside the checked effect subset"),
        ("unsafe_branch", "int unknown() noexcept;", "if (false) return unknown(); return 0;", "cannot verify the effects of 'unknown'"),
        ("discarded_branch", "int unknown() noexcept;", "if constexpr (false) return unknown(); return 0;", None),
        ("assert", "constexpr bool ok() { return true; }", "static_assert(ok()); return 0;", None),
    ):
        syntax(write(f"{name}.cpp", template.replace("DECLARATIONS", declarations).replace("BODY", body)), error=error)

    default_call = write("default_arg.cpp", """\
        #include "effects.hpp"
        [[=fx::trusted_contract<Read>{}]] int read(int, int) noexcept;
        [[=fx::trusted_contract<Empty>{}]] int callee(int = read(1, 2)) noexcept;
        [[=fx::contract<Empty>{}]] int check() noexcept {
          return callee();
        }
    """)
    default_report = syntax(default_call, error="'read' may use effect 'file::Read'")
    assert f"{default_call}:5:10: error:" in default_report, default_report
    assert '\n  5 |   return callee();\n    |          ^~~~~~~~\n' in default_report, default_report
    assert "this call evaluates a default argument that calls 'read'" in default_report, default_report
    unchecked_default = write("unchecked_default.cpp", default_call.read_text().replace('[[=fx::trusted_contract<Read>{}]] ', ''))
    unknown_default = syntax(unchecked_default, error="cannot verify the effects of 'read' because it has no effect contract")
    assert f"{unchecked_default}:5:10: error:" in unknown_default, unknown_default
    assert '\n  5 |   return callee();\n    |          ^~~~~~~~\n' in unknown_default, unknown_default
    assert "this call evaluates a default argument that calls 'read'" in unknown_default, unknown_default
    explicit_call = write("explicit_arg.cpp", default_call.read_text().replace('callee();', 'callee(0);'))
    syntax(explicit_call)

    # Exceed a 64-bit rights mask without conflating distinct effect tags.
    tags = ", ".join(f"Tag<{i}>" for i in range(144))
    large = f"""\
        #include "effects.hpp"
        template<int I> struct Tag;
        using All = fx::set<{tags}>;
        using TrustedTail = fx::trusted_contract<fx::set<Tag<143>>>;
        using CheckedAll = fx::contract<All>;
        [[=TrustedTail{{}}]] int tail() noexcept;
        [[=CheckedAll{{}}]] int check() noexcept {{ return tail(); }}
    """
    syntax(write("large.cpp", large))
    missing_tag = syntax(write("large_missing.cpp", large.replace(", Tag<143>>;", ">;")),
                         error="'tail' may use effect 'Tag<143>'")
    assert "the called function's contract permits 'Tag<143>'" in missing_tag, missing_tag
    assert "or allow the effect named by the callee's contract" in missing_tag, missing_tag

    with tempfile.TemporaryDirectory(prefix="yef-", dir=runtime_root("yef-")) as sockets:
        env = {key: value for key, value in os.environ.items() if key not in ("YCXX_DAEMON", "YCXX_NO_DAEMON")}
        env.update(YCXX_RUNTIME_DIR=sockets, YCXX_ROOT=str(root), YCXX_THREADS="2")

        def resident(*options, error=None):
            return invoke([*base, "--daemon=require", "-fsyntax-only", *options, *sources], error, env)

        def ran(trace, query):
            return any(row.get("kind") == query and row.get("outcome") in ("executed", "cutoff")
                       for row in map(json.loads, trace.splitlines()))

        try:
            assert ran(resident("--trace-engine=json"), "CheckEffectBody")
            write(rules.name, metadata.replace("&adapter, Read", "&adapter, fx::set<file::Read, file::Read>"))
            trace = resident("--trace-engine=json")
            assert not ran(trace, "CheckEffectBody") and not ran(trace, "EffectCallsFor"), trace
            write(rules.name, metadata.replace("&adapter, Read", "&adapter, Write"))
            error = "'adapter' may use effect"
            assert resident(error=error) == syntax(*sources, error=error)
            write(rules.name, metadata)
            resident()
            write(provider.name, provider_source.replace("return adapter(n);", "return foreign(n);")
                  .replace("int step", "int foreign(int) noexcept;\nint step"))
            error = "cannot verify the effects of 'foreign' because it has no effect contract"
            assert resident(error=error) == syntax(*sources, error=error)
            write(provider.name, provider_source)

            remote_caller = write("caller_contract.cpp", """\
                #include "effects.hpp"
                [[=fx::contract<fx::set<net::Read>>{}]] int run(int) noexcept;
            """)
            provider_contract = textwrap.dedent("""\
                #include "effects.hpp"
                [[=fx::trusted_contract<Read>{}]] int adapter(int) noexcept;
                [[=fx::contract<Read>{}]] int step(int) noexcept;
            """)
            remote_provider = write("provider_contract.cpp", provider_contract)
            remote_sources = (remote_caller, remote_provider, provider, caller)
            for inserted_lines in (0, 2):
                remote_provider.write_text('\n' * inserted_lines + provider_contract)
                remote_report = invoke([*base, "--daemon=require", "-fsyntax-only", *remote_sources], wrong_effect, env)
                assert remote_report == syntax(*remote_sources, error=wrong_effect), remote_report
                assert f"{caller}:4:10: error: {wrong_effect}" in remote_report, remote_report
                assert f"{remote_caller}:2:3: note: this contract lists the effects" in remote_report, remote_report
                assert f"{remote_provider}:{3 + inserted_lines}:3: note: the called function's contract permits 'file::Read'" in remote_report, remote_report
        finally:
            subprocess.run([compiler, "ctl", "shutdown"], cwd=root, env=env, capture_output=True, timeout=10)

    capability_source = """\
        #include <ycxx/capabilities.hpp>
        #include "effects.hpp"
        namespace caps = ycxx::capabilities;
        namespace own = ycxx::ownership;
        struct Store;
        using Grant = caps::token<Store, 1>;
        struct Store {
          static Grant grant() noexcept;
        };
        Grant Store::grant() noexcept { return Grant(1); }
        struct Permit { Grant grant; };
        Permit acquire() noexcept { return {Store::grant()}; }
        void release(Permit&& authority) noexcept { authority.grant.release(); }
        int read_store(const Permit& authority) noexcept {
          authority.grant.require<1>(1);
          return 21;
        }
        int read_other_scope(const Permit& authority) noexcept {
          authority.grant.require<1>(2);
          return 22;
        }
        int checked_read(const Permit& authority) noexcept {
          int first = read_store(authority);
          int second = read_store(authority);
          return first + second;
        }
        using Once = fx::set<fx::at_most<file::Read, 1>>;
        using Twice = fx::set<fx::at_most<file::Read, 2>>;
        using Rules = own::use_policy<own::affine<Permit>,
            own::creates<decltype(&acquire), &acquire>, own::consumes<decltype(&release), &release>,
            own::observes<decltype(&read_store), &read_store>,
            own::observes<decltype(&read_other_scope), &read_other_scope>,
            own::observes<decltype(&checked_read), &checked_read>,
            fx::trusted<decltype(&read_store), &read_store, Once>,
            fx::trusted<decltype(&read_other_scope), &read_other_scope, Once>,
            fx::bound<decltype(&checked_read), &checked_read, Twice>>;
        int main(int argc, char**) {
          auto authority = acquire();
          if (argc > 1) return read_other_scope(authority);
          int value = checked_read(authority);
          release(static_cast<Permit&&>(authority));
          return value != 42;
        }
    """
    capability = write("capability.cpp", capability_source)
    syntax(capability)
    denied = write("capability_denied.cpp", capability_source.replace("&checked_read, Twice", "&checked_read, Empty"))
    syntax(denied, error="'read_store' may use effect")
    syntax(write("capability_over_budget.cpp", capability_source.replace("&checked_read, Twice", "&checked_read, Once")),
           error="contract allows at most 1 use of effect")
    syntax(write("capability_after_release.cpp", capability_source.replace(
        "  return value != 42;", "  int again = checked_read(authority);\n  return again != 42;")),
        error="affine resource 'authority' may already have been consumed")

    direct_token_source = """\
        #include <ycxx/capabilities.hpp>
        #include "effects.hpp"
        namespace caps = ycxx::capabilities;
        namespace own = ycxx::ownership;
        struct Store;
        using Token = caps::token<Store, 1>;
        struct Store { static Token grant() noexcept; };
        const Token& authority_for_query() noexcept;
        static_assert(noexcept(authority_for_query().require<1>(1)));
        Token Store::grant() noexcept { return Token(1); }
        Token acquire() noexcept { return Store::grant(); }
        void release(Token&& token) noexcept { token.release(); }
        int seen;
        caps::scope_id selected;
        void read_settings(const Token& token) noexcept { token.require<1>(selected); ++seen; }
        void startup(const Token& token) noexcept { read_settings(token); read_settings(token); }
        using Once = fx::set<fx::at_most<file::Read, 1>>;
        using Twice = fx::set<fx::at_most<file::Read, 2>>;
        using Policy = own::use_policy<own::affine<Token>,
            own::creates<decltype(&acquire), &acquire>, own::consumes<decltype(&release), &release>,
            own::observes<decltype(&read_settings), &read_settings>, own::observes<decltype(&startup), &startup>,
            fx::trusted<decltype(&read_settings), &read_settings, Once>,
            fx::bound<decltype(&startup), &startup, Twice>>;
        int main(int argc, char**) {
          selected = argc == 1 ? 1 : 2;
          auto token = acquire();
          startup(token);
          release(static_cast<Token&&>(token));
          return seen != 2;
        }
    """
    direct_token = write("direct_token.cpp", direct_token_source)
    syntax(direct_token)
    syntax(write("direct_token_after_release.cpp", direct_token_source.replace(
        "  return seen != 2;", "  startup(token);\n  return seen != 2;")),
        error="affine resource 'token' may already have been consumed")
    syntax(write("direct_issuer_call.cpp", direct_token_source.replace(
        "auto token = acquire();", "auto token = Store::grant();")), error="registered factory")
    syntax(write("issuer_forward.cpp", direct_token_source.replace(
        "Token Store::grant() noexcept { return Token(1); }",
        "Token&& existing() noexcept;\nToken Store::grant() noexcept { return Token(existing()); }")),
        error="ownership checking cannot return a resource through result type")
    issuer_source = direct_token_source.replace("Token Store::grant()", """\
        struct Receipt { caps::scope_id scope; };
        Receipt issue_receipt() noexcept { return {1}; }
        Receipt outside{1};
        caps::scope_id inspect_scope(const Receipt& receipt) noexcept { return receipt.scope; }
        Token Store::grant()""") + """\
        using ReceiptPolicy = own::use_policy<own::linear<Receipt>,
            own::creates<decltype(&issue_receipt), &issue_receipt>,
            own::observes<decltype(&inspect_scope), &inspect_scope>>;
    """
    syntax(write("issuer_scope_escape.cpp", issuer_source.replace("Token(1)", "Token(inspect_scope(outside))")),
           error="an ownership protocol operation requires a named owner")
    syntax(write("issuer_leaks_receipt.cpp", issuer_source.replace(
        "{ return Token(1); }", "{ auto receipt = issue_receipt(); return Token(1); }")),
        error="ownership checking cannot return a resource through result type")
    syntax(write("unrelated_release.cpp", direct_token_source + """\
        struct Unrelated { int state_; void release() noexcept { ++state_; } };
        using Extra = own::use_policy<own::affine<Unrelated>>;
    """), error="this resource use is outside the checked protocol")

    capability_header = (pathlib.Path(include) / "ycxx" / "capabilities.hpp").read_text()

    def reject_modified_token(name, header):
        modified = write(f"{name}.hpp", header)
        source = direct_token_source.replace("<ycxx/capabilities.hpp>", f'"{modified.name}"')
        syntax(write(f"{name}.cpp", source), error="this resource use is outside the checked protocol")

    reject_modified_token("scope_address_escape", capability_header.replace(
        "using scope_id = unsigned long long;",
        "using scope_id = unsigned long long;\ninline const scope_id* escaped_scope;").replace(
        "state_.observe();", "escaped_scope = &this->scope_;\n    state_.observe();"))
    reject_modified_token("guard_address_escape", capability_header.replace(
        "using scope_id = unsigned long long;",
        "using scope_id = unsigned long long;\ninline ownership::affine_state* escaped_guard;").replace(
        "state_.consume();", "escaped_guard = &this->state_; state_.consume();"))
    reject_modified_token("scope_write", capability_header.replace("scope_id scope_;", "mutable scope_id scope_;").replace(
        "state_.observe();", "scope_ = scope;\n    state_.observe();"))

    handler_source = """\
        #include "effects.hpp"
        #include <ycxx/effects/handler.hpp>
        struct Reader {
          int data;
          int operator()(int index) { return data + index; }
        };
        using Scope = fx::scoped_handler<file::Read, Reader>;
        [[=fx::trusted_contract<Read>{}]] int mediated(Scope& scope, int index) {
          return scope.perform(index);
        }
        [[=fx::contract<Read>{}]] int checked(Scope& scope) { return mediated(scope, 1); }
        int main() {
          Reader first{41}, second{51};
          Scope primary(first);
          {
            Scope alternate(second);
            if (checked(alternate) != 52) return 1;
          }
          return checked(primary) != 42;
        }
    """
    scope_handler = write("handler.cpp", handler_source)
    syntax(scope_handler)
    syntax(write("handler_denied.cpp", handler_source.replace("fx::contract<Read>", "fx::contract<Empty>")),
           error="'mediated' may use effect")

    checked_handler_source = """\
        #include "effects.hpp"
        #include <ycxx/effects/handler.hpp>
        using Once = fx::set<fx::at_most<file::Write, 1>>;
        [[=fx::contract<Empty>{}]] int pure(int n) noexcept { return n + 1; }
        [[=fx::trusted_contract<Once>{}]] int write(int n) noexcept { return n + 10; }
        using Scope = fx::scoped_handler<file::Read, decltype(pure)>;
        [[=fx::contract<Once>{}]] int checked(int n) {
          Scope outer(pure);
          int result = outer.perform(n);
          {
            Scope inner(write);
            result += inner.perform(n);
          }
          return result + outer.perform(n);
        }
        int main() { return checked(1) != 15; }
    """
    direct_handler = write("direct_handler.cpp", checked_handler_source)
    syntax(direct_handler)
    typed_handler_source = checked_handler_source.replace("[[=fx::contract<Empty>{}]] ", "")
    typed_handler_source = typed_handler_source.replace("[[=fx::trusted_contract<Once>{}]] ", "")
    typed_handler_source = typed_handler_source.replace("[[=fx::contract<Once>{}]] ", "") + """
        using ActiveHandler = fx::use_policy<
            fx::bound<decltype(&pure), &pure, Empty>,
            fx::trusted<decltype(&write), &write, Once>,
            fx::bound<decltype(&checked), &checked, Once>>;
    """
    syntax(write("typed_handler.cpp", typed_handler_source))
    syntax(write("direct_handler_empty.cpp", checked_handler_source.replace("contract<Once>{}]] int checked",
                 "contract<Empty>{}]] int checked")),
           error="'write' may use effect")
    syntax(write("direct_handler_twice.cpp", checked_handler_source.replace("result += inner.perform(n);",
                 "result += inner.perform(n) + inner.perform(n);")), error="contract allows at most 1 use of effect")
    syntax(write("direct_handler_escape.cpp", checked_handler_source.replace("int result = outer.perform(n);",
                 "auto& alias = outer; int result = outer.perform(n);")),
           error="checked scoped handler 'outer' can only be used through a direct 'perform' call")

    altered_handler = checked_handler_source.replace("#include <ycxx/effects/handler.hpp>", """
        void foreign() noexcept;
        namespace ycxx::effects {
          template<class Tag, class Implementation>
          class scoped_handler {
            Implementation& implementation_;
          public:
            scoped_handler(Implementation& implementation) noexcept : implementation_(implementation) { foreign(); }
            template<class... Args>
            decltype(auto) perform(Args&&... args) { return implementation_(static_cast<Args&&>(args)...); }
          };
        }
    """)
    invalid_wrapper = "scoped handler wrapper must bind and forward to its function without other operations"
    syntax(write("altered_constructor.cpp", altered_handler), error=invalid_wrapper)
    syntax(write("altered_perform.cpp", altered_handler.replace("{ foreign(); }", "{}").replace(
        "{ return implementation_", "{ foreign(); return implementation_")), error=invalid_wrapper)

    wrapper_source = (pathlib.Path(include) / "ycxx" / "effects" / "handler.hpp").read_text()
    wrapper = write("dispatch.hpp", wrapper_source)
    local_handler = write("local_handler.cpp", checked_handler_source.replace(
        "<ycxx/effects/handler.hpp>", '"dispatch.hpp"'))
    with tempfile.TemporaryDirectory(prefix="yef-handler-", dir=runtime_root("yef-handler-")) as sockets:
        handler_env = dict(env, YCXX_RUNTIME_DIR=sockets)
        resident_handler = [*base, "--daemon=require", "-fsyntax-only", local_handler]
        try:
            invoke(resident_handler, env=handler_env)
            write(wrapper.name, wrapper_source.replace("namespace ycxx::effects {",
                "namespace ycxx::effects { void foreign() noexcept;").replace(
                ": implementation_(implementation) {}", ": implementation_(implementation) { foreign(); }"))
            assert invoke(resident_handler, invalid_wrapper, handler_env) == syntax(local_handler, error=invalid_wrapper)
        finally:
            subprocess.run([compiler, "ctl", "shutdown"], cwd=root, env=handler_env, capture_output=True, timeout=10)

    checked_provider_declaration = "[[=fx::contract<Empty>{}]] int pure(int n) noexcept"
    checked_provider_definition = checked_provider_declaration + " { return n + 1; }"
    handler_caller = write("handler_caller.cpp", checked_handler_source.replace(
        checked_provider_definition, checked_provider_declaration + ";"))
    handler_peer = write("handler_peer.cpp", '#include "effects.hpp"\n' + checked_provider_definition + "\n")
    unchecked_handler_peer = write("unchecked_handler_peer.cpp", handler_peer.read_text().replace(
        "[[=fx::contract<Empty>{}]] ", ""))

    effect_header = '#include <ycxx/effects.hpp>\nnamespace fx = ycxx::effects;\n'
    local_tag = 'namespace { struct Audit {}; }\n'
    grade = 'using OneAudit = fx::set<fx::at_most<Audit, 1>>;\n'
    local_effect = write("local_effect_identity.cpp", effect_header + local_tag + grade + """\
        namespace {
        [[=fx::trusted_contract<OneAudit>{}]] int record(int n) noexcept { return n + 1; }
        [[=fx::contract<OneAudit>{}]] int local_leaf(int n) noexcept { return record(n); }
        }
        [[=fx::contract<OneAudit>{}]] int local_signature(const Audit*, int n) noexcept { return local_leaf(n); }
        int main() { return local_signature(nullptr, 6) != 7; }
    """)
    effect_roles = """\
        #ifdef CALLER
        [[=fx::contract<OneAudit>{}]] int leaf(int) noexcept;
        [[=fx::contract<OneAudit>{}]] int caller(int n) noexcept { return leaf(n); }
        int main() { return caller(6) != 7; }
        #else
        namespace {
        [[=fx::trusted_contract<OneAudit>{}]] int record(int n) noexcept { return n + 1; }
        }
        [[=fx::contract<OneAudit>{}]] int leaf(int n) noexcept { return record(n); }
        #endif
    """
    named_effect = write("named_effect_identity.cpp", effect_header + 'struct Audit {};\n' + grade + effect_roles)
    object_effect = write("external_object_effect_identity.cpp", effect_header + """\
        inline int key = 1;
        inline int other_key = 2;
        template<int*> struct TagFor {};
        template<int* Key> struct Profile {
          static int read(int n) noexcept { return *Key + n; }
        };
        #ifdef CHANGE_KEY
        using Audit = TagFor<&other_key>;
        #else
        using Audit = TagFor<&key>;
        #endif
    """ + grade + effect_roles.replace("return n + 1;", "return Profile<&key>::read(n);"))
    named_effects = [
        named_effect,
        write("external_function_effect_identity.cpp", effect_header + """\
            inline void key() noexcept {}
            template<void (*)() noexcept> struct TagFor {};
            using Audit = TagFor<&key>;
        """ + grade + effect_roles),
        object_effect,
    ]
    unstable_providers = [
        write("local_tag_provider.cpp", effect_header + local_tag + grade + effect_roles),
        write("nested_tag_provider.cpp", effect_header + """\
            namespace { struct LocalAudit {}; }
            template<class Tag> struct Wrapper {};
            using Audit = Wrapper<Wrapper<LocalAudit>>;
        """ + grade + effect_roles),
        write("static_function_tag_provider.cpp", effect_header + """\
            static void key() noexcept {}
            template<void (*)() noexcept> struct TagFor {};
            using Audit = TagFor<&key>;
        """ + grade + effect_roles),
        write("static_object_tag_provider.cpp", effect_header + """\
            static int key = 1;
            template<int*> struct TagFor {};
            using Audit = TagFor<&key>;
        """ + grade + effect_roles),
    ]
    # The calling body has native local binding. Only its verified or trusted need is exported.
    unstable_requirements = []
    for contract, description in (("contract", "verified effect bound"), ("trusted_contract", "trusted effect bound")):
        source = write(f"local_tag_{contract}_requirement.cpp", effect_header + local_tag + grade + f"""\
            [[=fx::{contract}<OneAudit>{{}}]] int record(int) noexcept;
            namespace {{
            [[=fx::contract<OneAudit>{{}}]] int local_leaf(int n) noexcept {{ return record(n); }}
            }}
            int main() {{ return local_leaf(6) != 7; }}
        """)
        unstable_requirements.append((source, description))

    def verify_effect_tag_exports(target, suffix, can_run):
        local_obj = root / f"local-effect-{suffix}.o"
        local_exe = root / f"local-effect-{suffix}"
        invoke([*target, "-fsyntax-only", local_effect])
        invoke([*target, "-c", local_effect, "-o", local_obj])
        invoke([*target, local_obj, "-o", local_exe])
        if can_run:
            subprocess.run([local_exe], check=True, timeout=10)

        for source in named_effects:
            caller_obj = root / f"{source.stem}-{suffix}-caller.o"
            provider_obj = root / f"{source.stem}-{suffix}-provider.o"
            exe = root / f"{source.stem}-{suffix}"
            invoke([*target, "-DCALLER", "-c", source, "-o", caller_obj])
            invoke([*target, "-c", source, "-o", provider_obj])
            invoke([*target, caller_obj, provider_obj, "-o", exe])
            if can_run:
                subprocess.run([exe], check=True, timeout=10)
            if source == named_effect:
                # An earlier record carries no evidence of stable tag identity.
                payload = provider_obj.read_bytes()
                assert payload.count(b"__ycxx_policy.3.effect.have.") == 1
                legacy = root / f"legacy-effect-{suffix}.o"
                legacy.write_bytes(payload.replace(b"__ycxx_policy.3.effect.have.", b"__ycxx_policy.2.effect.have."))
                denied_exe = root / f"denied-effect-{suffix}"
                invoke([*target, caller_obj, legacy, "-o", denied_exe],
                       error="legacy checked effect metadata requires rebuilding")
                assert not denied_exe.exists()
            elif source == object_effect:
                changed_obj = root / f"changed-effect-key-{suffix}.o"
                denied_exe = root / f"denied-effect-key-{suffix}"
                invoke([*target, "-DCHANGE_KEY", "-c", source, "-o", changed_obj])
                invoke([*target, caller_obj, changed_obj, "-o", denied_exe], error="no matching guarantee")
                assert not denied_exe.exists()

        for source in unstable_providers:
            invoke([*target, "-fsyntax-only", source])
        unstable_guarantees = [(source, "verified effect bound") for source in unstable_providers]
        for source, description in unstable_guarantees + unstable_requirements:
            obj = root / f"{source.stem}-{suffix}.o"
            text = invoke([*target, "-c", source, "-o", obj], error="has no stable cross-object identity")
            assert f"cannot export a {description}" in text and "effect tag" in text, text
            assert not obj.exists()

        # Change the tag's linkage while preserving the header's size and timestamp.
        named_tag = "namespace site { struct Tag {}; }\nusing Audit = site::Tag;\n"
        local_tag = "namespace      { struct Tag {}; }\nusing Audit =       Tag;\n"
        tag_header = write("edited_tag.hpp", named_tag)
        editable = write("edited_tag.cpp", '#include "edited_tag.hpp"\n' + effect_header + grade + effect_roles)
        obj = root / f"edited-tag-{suffix}.o"
        command = ["-c", editable, "-o", obj]
        resident = ["--daemon=require" if option == "--no-daemon" else option for option in target]
        with tempfile.TemporaryDirectory(prefix="yef-tag-", dir=runtime_root("yef-tag-")) as sockets:
            cache_env = dict(env, YCXX_RUNTIME_DIR=sockets)
            try:
                invoke([*resident, *command], env=cache_env)
                original = obj.read_bytes()
                assert b"__ycxx_policy.3.effect.have." in original
                stamp = tag_header.stat()
                write(tag_header.name, local_tag)
                os.utime(tag_header, ns=(stamp.st_atime_ns, stamp.st_mtime_ns))
                edited = tag_header.stat()
                assert (edited.st_size, edited.st_mtime_ns) == (stamp.st_size, stamp.st_mtime_ns)
                obj.unlink()
                error = "has no stable cross-object identity"
                assert invoke([*resident, *command], error, cache_env) == invoke([*target, *command], error)
                assert not obj.exists()
                write(tag_header.name, named_tag)
                os.utime(tag_header, ns=(stamp.st_atime_ns, stamp.st_mtime_ns))
                invoke([*resident, *command], env=cache_env)
                assert obj.read_bytes() == original
            finally:
                subprocess.run([compiler, "ctl", "shutdown"], cwd=root, env=cache_env, capture_output=True, timeout=10)

    darwin = [*base, "--no-daemon", "--target=arm64-apple-darwin"]
    explicit_archive = root / "explicit.a"
    explicit_archive.write_bytes(b"!<arch>\n")
    unavailable_output = root / "unsupported-checked-link"
    mode_error = "checked policy verification is unavailable for explicit archive inputs"
    unavailable = invoke([*darwin, *sources, explicit_archive, "-o", unavailable_output], error=mode_error)
    assert unavailable.count(mode_error) == 1, unavailable
    assert "checked links accept source files or ordinary objects" in unavailable and not unavailable_output.exists()

    verify_effect_tag_exports(darwin, "darwin", sys.platform == "darwin" and platform.machine() in ("arm64", "aarch64"))
    verify_effect_tag_exports([*base, "--no-daemon", "--target=x86_64-linux-gnu", "-nostdlib"], "linux",
                              sys.platform.startswith("linux") and platform.machine() == "x86_64")
    # PARITY: by design: cross-link AArch64 ELF everywhere and run it only on an arm64 Linux host.
    aarch64_linux = [*base, "--no-daemon", "--target=aarch64-unknown-linux-gnu", "-nostdlib"]
    aarch64_linux_host = sys.platform.startswith("linux") and platform.machine() in ("arm64", "aarch64")
    verify_effect_tag_exports(aarch64_linux, "aarch64-linux", aarch64_linux_host)
    darwin_capability = root / "darwin-capability"
    invoke([*darwin, capability, "-o", darwin_capability])
    assert darwin_capability.read_bytes().startswith(bytes.fromhex("cffaedfe"))
    darwin_direct_token = root / "darwin-direct-token"
    invoke([*darwin, direct_token, "-o", darwin_direct_token])
    assert darwin_direct_token.read_bytes().startswith(bytes.fromhex("cffaedfe"))
    darwin_objects = []
    for source in (handler_caller, handler_peer, unchecked_handler_peer):
        obj = source.with_suffix(".darwin.o")
        invoke([*darwin, "-c", source, "-o", obj])
        darwin_objects.append(obj)
    darwin_caller, darwin_peer, darwin_unchecked = darwin_objects
    darwin_program = root / "darwin-handler"
    invoke([*darwin, darwin_caller, darwin_peer, "-o", darwin_program])
    assert darwin_program.read_bytes().startswith(bytes.fromhex("cffaedfe"))
    darwin_rejected = root / "darwin-handler-unverified"
    invoke([*darwin, darwin_caller, darwin_unchecked, "-o", darwin_rejected], error="has no matching guarantee")
    assert not darwin_rejected.exists()

    write("joint.hpp", """\
        #pragma once
        #include <ycxx/effects.hpp>
        namespace own = ycxx::ownership;
        namespace fx = ycxx::effects;
        struct Ticket { int value; };
        struct Audit;
        using AuditOnce = fx::set<fx::at_most<Audit, 1>>;
        #ifdef WIDE_GRADE
        using InspectBound = fx::set<fx::at_most<Audit, 2>>;
        #else
        using InspectBound = AuditOnce;
        #endif
        #ifdef WIDE_RESULT
        using Observation = long;
        #else
        using Observation = int;
        #endif
        Observation inspect(const Ticket&) noexcept;
        int forward_ticket(const Ticket&) noexcept;
        Ticket issue() noexcept;
        void finish(Ticket&&) noexcept;
        #ifndef EFFECT_ONLY
        using Own = own::use_policy<own::linear<Ticket>,
            own::verified_observes<decltype(&inspect), &inspect>,
            own::verified_observes<decltype(&forward_ticket), &forward_ticket>,
            own::creates<decltype(&issue), &issue>, own::consumes<decltype(&finish), &finish>>;
        #endif
        #ifndef OWNERSHIP_ONLY
        using Bounds = fx::use_policy<
            fx::bound<decltype(&inspect), &inspect, InspectBound>,
            fx::bound<decltype(&forward_ticket), &forward_ticket, AuditOnce>>;
        #endif
    """)
    joint_leaf = write("joint_leaf.cpp", """\
        #include "joint.hpp"
        Observation inspect(const Ticket& ticket) noexcept { return ticket.value; }
    """)
    joint_forward = write("joint_forward.cpp", """\
        #include "joint.hpp"
        int forward_ticket(const Ticket& ticket) noexcept { return inspect(ticket); }
    """)
    joint_entry = write("joint_entry.cpp", """\
        #include "joint.hpp"
        Ticket issue() noexcept { return {42}; }
        void finish(Ticket&& ticket) noexcept { if (ticket.value != 42) __builtin_trap(); }
        int main() {
          auto ticket = issue();
          const auto& view = ticket;
          const auto& alias = view;
          int observed = forward_ticket(alias);
          finish(static_cast<Ticket&&>(ticket));
          return observed != 42;
        }
    """)
    joint_annotation = write("joint_annotation.cpp", """\
        #include "joint.hpp"
        [[=own::operation::verified_observes]] [[=fx::contract<AuditOnce>{}]]
        Observation inspect(const Ticket&) noexcept;
    """)
    syntax(joint_entry, joint_forward, joint_leaf, joint_annotation)
    late_observation = write("joint_late.cpp", joint_entry.read_text().replace(
        "return observed != 42;", "int later = forward_ticket(alias);\n  return later != observed;"))
    syntax(late_observation, joint_forward, joint_leaf, error="may still have a live shared borrow 'alias'")
    syntax(write("observer_enum_result.cpp", """\
        #include <ycxx/ownership.hpp>
        namespace own = ycxx::ownership;
        enum class Level { low, high };
        struct [[=own::resource_mode::affine]] Reading { Level level; };
        [[=own::operation::verified_observes]] Level inspect(const Reading& reading) noexcept {
          return reading.level;
        }
    """))
    syntax(write("observer_pointer_result.cpp", """\
        #include "joint.hpp"
        const int* expose(const Ticket& ticket) noexcept { return &ticket.value; }
        using Invalid = own::use_policy<own::verified_observes<decltype(&expose), &expose>>;
    """), error="ownership operation signature does not match")

    def verify_joint_proofs(target, output):
        objects = [source.with_suffix(".joint.o") for source in (joint_entry, joint_forward, joint_leaf)]
        for source, obj in zip((joint_entry, joint_forward, joint_leaf), objects):
            invoke([*target, "-c", source, "-o", obj])
        invoke([*target, *objects, "-o", output])
        # An explicit object can precede a source even when the driver adds runtime archives.
        invoke([*target, objects[1], joint_entry, objects[2], "-o", output])
        incomplete = root / "joint_incomplete.o"
        denied = root / "joint_denied"
        for retained, missing in (("OWNERSHIP_ONLY", "verified effect bound"),
                                  ("EFFECT_ONLY", "verified observation")):
            invoke([*target, f"-D{retained}", "-c", joint_leaf, "-o", incomplete])
            outcome = invoke([*target, *objects[:2], incomplete, "-o", denied], error=missing)
            assert "has no matching guarantee" in outcome and not denied.exists(), outcome
        invoke([*target, "-DWIDE_GRADE", "-c", joint_leaf, "-o", incomplete])
        outcome = invoke([*target, *objects[:2], incomplete, "-o", denied], error="verified effect bound")
        assert "has no matching guarantee" in outcome and "verified observation" not in outcome, outcome
        assert not denied.exists()
        invoke([*target, "-DWIDE_RESULT", "-c", joint_leaf, "-o", incomplete])
        outcome = invoke([*target, *objects[:2], incomplete, "-o", denied], error="has no matching guarantee")
        assert any("verified observation" in line and "has no matching guarantee" in line
                   for line in outcome.splitlines()), outcome
        assert not denied.exists()

    joint_darwin = root / "joint-darwin"
    verify_joint_proofs(darwin, joint_darwin)
    joint_aarch64_linux = root / "joint-aarch64-linux"
    verify_joint_proofs(aarch64_linux, joint_aarch64_linux)
    if aarch64_linux_host:
        subprocess.run([joint_aarch64_linux], check=True, timeout=10)
    assert joint_darwin.read_bytes().startswith(bytes.fromhex("cffaedfe"))
    # PARITY: by design: only native arm64 Darwin can execute the Mach-O output.
    if sys.platform == "darwin" and platform.machine() in ("arm64", "aarch64"):
        for executable in (darwin_capability, darwin_direct_token, joint_darwin):
            subprocess.run([executable], check=True, timeout=10)

    if sys.platform.startswith("linux") and platform.machine() == "x86_64":
        resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
        executable = root / "effects"
        native = [*base, "--no-daemon", "--target=x86_64-linux-gnu", "-nostdlib"]
        verify_joint_proofs(native, executable)
        subprocess.run([executable], check=True, timeout=10)
        invoke([*native, "-o", executable, *sources, annotations])
        subprocess.run([executable], check=True, timeout=10)
        invoke([*native, "-o", executable, capability])
        subprocess.run([executable], check=True, timeout=10)
        denied_scope = subprocess.run([executable, "wrong-scope"], timeout=10)
        assert denied_scope.returncode == -signal.SIGILL, denied_scope
        invoke([*native, "-o", executable, direct_token])
        subprocess.run([executable], check=True, timeout=10)
        denied_scope = subprocess.run([executable, "wrong-scope"], timeout=10)
        assert denied_scope.returncode == -signal.SIGILL, denied_scope
        invoke([*native, "-o", executable, scope_handler])
        subprocess.run([executable], check=True, timeout=10)
        invoke([*native, "-o", executable, direct_handler])
        subprocess.run([executable], check=True, timeout=10)

        def compile_object(source, name):
            obj = root / (name + ".o")
            invoke([*native, "-c", source, "-o", obj])
            return obj

        def link(*inputs, error=None):
            return invoke([*native, "-o", executable, *inputs], error)

        caller_object = compile_object(handler_caller, "handler_caller")
        peer_object = compile_object(handler_peer, "handler_peer")
        link(caller_object, peer_object)
        subprocess.run([executable], check=True, timeout=10)
        link(caller_object, compile_object(unchecked_handler_peer, "unchecked_handler_peer"),
             error="has no matching guarantee")

        # Independent compilations intern the same set in a different order. The provider
        # forwards through another checked provider, so the first guarantee alone is insufficient.
        leaf_source = """\
            #include "effects.hpp"
            int adapter(int n) noexcept { return n + 4; }
        """
        verified_adapter = "fx::bound<decltype(&adapter), &adapter, Read>"
        leaf = write("leaf.cpp", leaf_source + f"using Leaf = fx::use_policy<{verified_adapter}>;\n")
        stage_source = """\
            #include "effects.hpp"
            int step(int n) noexcept { return adapter(n); }
        """
        stage = write("stage.cpp", stage_source + f"""\
            using Some = fx::set<file::Write, file::Read, file::Read>;
            using Stage = fx::use_policy<{verified_adapter}, fx::bound<decltype(&step), &step, Some>>;
        """)
        entry = write("entry.cpp", caller.read_text() + """\
            using Effects = fx::set<file::Read, file::Write>;
            using Entry = fx::use_policy<fx::bound<decltype(&step), &step, Effects>,
                                         fx::bound<decltype(&run), &run, Effects>>;
        """)
        obj_leaf = compile_object(leaf, "leaf")
        obj_stage = compile_object(stage, "stage")
        obj_entry = compile_object(entry, "entry")
        link(obj_entry, obj_stage, obj_leaf)
        subprocess.run([executable], check=True, timeout=10)
        invoke([arg for arg in native if arg != "-fcheck-policies"] +
               ["-o", executable, obj_entry, obj_stage, obj_leaf])
        subprocess.run([executable], check=True, timeout=10)
        link(entry, obj_stage, obj_leaf)
        subprocess.run([executable], check=True, timeout=10)
        diagnostic = link(obj_entry, obj_stage, error="requires one strong definition")
        assert "verified effect bound" in diagnostic and obj_stage.name in diagnostic, diagnostic

        unchecked_leaf = compile_object(write("unchecked_leaf.cpp", leaf_source), "unchecked_leaf")
        diagnostic = link(obj_entry, obj_stage, unchecked_leaf, error="has no matching guarantee")
        assert "verified effect bound" in diagnostic and unchecked_leaf.name in diagnostic, diagnostic
        different = write("different.cpp", leaf.read_text().replace("&adapter, Read", "&adapter, Empty"))
        different_leaf = compile_object(different, "different")
        diagnostic = link(obj_entry, obj_stage, different_leaf, error="has no matching guarantee")
        assert "verified effect bound" in diagnostic and different_leaf.name in diagnostic, diagnostic

        trusted_stage = write("trusted_stage.cpp", stage.read_text().replace(
            verified_adapter, "fx::trusted<decltype(&adapter), &adapter, Read>"))
        obj_trusted = compile_object(trusted_stage, "trusted_stage")
        link(obj_entry, obj_trusted, unchecked_leaf)
        subprocess.run([executable], check=True, timeout=10)
        diagnostic = link(obj_entry, obj_trusted, obj_leaf, error="conflicts with a verified bound")
        assert obj_trusted.name in diagnostic and obj_leaf.name in diagnostic, diagnostic
        diagnostic = link(obj_entry, obj_trusted, obj_stage, obj_leaf, error="conflicts with a verified bound")
        assert f"'{obj_stage}' requires a definition checked against its effect bound" in diagnostic, diagnostic
        other_trust = write("other_trust.cpp", """\
            #include "effects.hpp"
            int extra_read(int n) noexcept { return adapter(n); }
            using Other = fx::use_policy<fx::trusted<decltype(&adapter), &adapter, Write>,
                                         fx::bound<decltype(&extra_read), &extra_read, Write>>;
        """)
        obj_other_trust = compile_object(other_trust, "other_trust")
        diagnostic = link(obj_entry, obj_trusted, unchecked_leaf, obj_other_trust,
                          error="conflicting trusted effect contracts")
        assert obj_trusted.name in diagnostic and obj_other_trust.name in diagnostic, diagnostic

        stripped = root / "stripped.o"
        payload = obj_leaf.read_bytes()
        stripped.write_bytes(payload.replace(b"__ycxx_policy.3.effect.have.", b"__xxxx_policy.3.effect.have."))
        assert stripped.read_bytes() != payload
        link(obj_entry, obj_stage, stripped, error="incomplete checked policy metadata")

        resident_leaf = root / "resident_leaf.o"
        resident_leaf.write_bytes(payload)
        with tempfile.TemporaryDirectory(prefix="yef-link-", dir=runtime_root("yef-link-")) as sockets:
            link_env = dict(env, YCXX_RUNTIME_DIR=sockets)
            resident_native = [arg if arg != "--no-daemon" else "--daemon=require" for arg in native]
            args = [*resident_native, "-o", executable, obj_entry, obj_stage, resident_leaf]
            try:
                invoke(args, env=link_env)
                replacement = root / "replacement.o"
                replacement.write_bytes(different_leaf.read_bytes())
                replacement.replace(resident_leaf)
                error = "has no matching guarantee"
                assert invoke(args, error, link_env) == link(obj_entry, obj_stage, resident_leaf, error=error)
            finally:
                subprocess.run([compiler, "ctl", "shutdown"], cwd=root, env=link_env, capture_output=True, timeout=10)

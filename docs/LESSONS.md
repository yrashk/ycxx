# Lessons: common solutions

Recipes for situations agents keep running into (DECISIONS §8). Each entry gives the symptom,
what to do, and where it was learned. Read this file before starting work. Add an entry when you
recover from a time sink, fix an entry that turned out wrong, and delete one that no longer
applies. A lesson that becomes a rule moves to DECISIONS or AGENTS.md and leaves a pointer here.

## Orchestration and sessions

- **A rewrite must own the temporary file it cleans up.** A predictable sibling name can
  already point to someone else's file. Stage the replacement in a private directory beside
  the destination and carry the failing stage separately from its path spelling. Test missing
  parents, existing directories, and a pre-existing symlink at the old name. Learned on #3166.

- **Merges by several agents race; one operator batches them into a train.** On 2026-12-04 and
  12-05, several agents gated and merged PRs at once, and each gate tested a `main` that had moved
  by the time it merged. One driver then held the merge lock for 50 minutes while it waited for a
  build, which stalled every other merge. With the lock held only briefly, the 4-core machine still
  ran one 30-minute gate per PR, and nothing merged for 30 minutes with six PRs waiting.
  - Do: workers queue a PR once its Linux CI is green. The operator merges the queued heads in
    order onto `main` at M, gates the result once, then, holding the merge lock for seconds, merges
    each PR with `sha=<head>` while `main` is still M and checks that `main`'s tree equals the gated
    tree. If `main` moved, gate again.
  - Do: never wait for the build lock, build, test or debug while holding the merge lock.
  - Do: add a LESSONS entry at the end of the section it belongs to, not at the end of the file.
    Entries appended at the end conflict with each other, and the first train dropped two PRs
    for that.
  - Learned on #2538 and #2488.

- **`tools/test --fast` does not run the draft XFAILs.** It skips the slow `draft/` expectations,
  so a change can turn a draft XFAIL into an XPASS or a failure that only `main`'s full run shows.
  `tools/test build draft` builds and runs no tests.
  - Do: a merge gate, the train's included, runs `tools/test build core draft` after
    `tools/test --fast`.
  - Learned on #2488.

- **A red `main` can hide behind its newer runs.** `ci` on `main` keeps only the running run and
  the newest pending one, so a merge burst drops the runs between them, and the macOS job, which
  waits for a scarce runner, often reports late or is cancelled for a given `main` commit.
  - Do: to see whether `main` is red on macOS, also read a recent PR's `macos-arm64` job, which
    tests the PR merged with `main`: failures it shares with other PRs are `main`'s.
  - Learned on #2488 and #2538.

- **A workflow that never starts is a red build nobody sees.** From 2026-12-03T00:56Z every
  `pull_request_target` run of `trust.yml` ended in `startup_failure`: GitHub's new default
  Actions policy for public repositories blocks that trigger. A startup failure has no jobs and
  no log, and is not a check run, so PRs looked green and 53 runs and 22 merges went by without
  `trust/origin`. Only the run's page in the web UI named the policy.
  - Do: when reading a PR's checks, also look for workflow runs that ended in `startup_failure`
    (`gh api repos/{owner}/{repo}/actions/runs?status=startup_failure`), and open one in the UI.
  - Do: `trust.yml` needs the repository Actions policy `pull_request_target_trust`: active,
    workflow path `.github/workflows/trust.yml`, events `pull_request_target`, `issues`,
    `issue_comment`, `pull_request_review`, `pull_request_review_comment`. libycxx has the same.
  - Learned on #2083.

- **Cancelling superseded runs on a busy `main` means no run on `main` finishes.** On
  2026-12-04, `main` took a merge about every ten minutes, and `ci.yml` cancelled the running run
  on each push. No `ci` run on `main` finished after 07:00 UTC: 24 in a row were cancelled. The
  macOS tests, the feature-map publish and the playground image all stopped, while each PR's own
  run still looked fine.
  - Do: cancel in progress only for pull requests (`cancel-in-progress: ${{ github.event_name ==
    'pull_request' }}`, as `pages.yml` already did). On `main`, GitHub keeps the running run and
    the newest pending one, and drops older pending runs.
  - Do: when a job that runs only on `main` looks stuck, check how its recent runs ended, not only
    the last failure.
  - Learned on #1990.

- **A common idiom with no test can be broken from the start.** `template <class T,
  enable_if_t<C<T>, int> = 0>` failed in every ycxx binary, and so did `template <class T, T N =
  0>`, yet no test under `tests/` used either form. Header matrices showed the failure only as
  `<any>`'s first error, behind a `const_cast` gap, so the defect looked like a corner case.
  - Do: when a header error names a widely used idiom, write the idiom's three-line form first
    and grep `tests/` for it. A missing test is the finding.
  - Learned on #2481.

- **Reduce a header error from the construct outward, not from its context inward.** #2396 was
  filed as a dependent `const_cast` whose trigger was "not yet isolated". The candidates were the
  dependent call around it and the current instantiation. A `const_cast<S&>(s)` in a plain
  function failed the same way: class and array reference casts were simply unsupported.
  - Do: before suspecting the template context, try the failing construct alone in a
    non-template function. Then add the context back one layer at a time.
  - Learned on #2396.

- **A claim on a shared issue does not show unpushed work.** Two sessions held slices of #209.
  One kept a dependent `sizeof(T)` in signatures on a branch it had not pushed yet. The other
  needed `sizeof(T) * E` inside a conditional and wrote the same substitution code again. That
  code was dropped once #2127 appeared.
  - Do: before writing code that a sibling slice could own, read its claim comment for the
    branch name and check `git ls-remote origin <branch>`. If the branch is not there, ask the
    coordinator or the claimer before writing the shared part. Stack on their branch once it
    is pushed.
  - Learned on #209 (#2127).
  - A sha in a comment is not a saved change either. #3215's claimer reported its fix "staged in
    cumulative release candidate e96ab75e7" and stopped; neither that commit nor the fix's own
    were ever pushed, so the takeover had to write it again. Push the branch before naming a
    commit in a comment, and when taking over, try `git fetch origin <sha>` once and move on.

- **A PR stacked on unmerged bases can outlive them.** #2134 sat on #2127, which sat on #2111.
  Main moved under all three until the merge driver skipped #2134 for conflicts in `src/`. By
  then #2164 had landed what #2127 added. A cherry-pick of #2134's one commit onto main applied
  to `src/` cleanly, and the four doc conflicts took minutes.
  - Do: before merging main into a stale stack, run the base PR's tests on main. If they pass,
    cherry-pick the top commit onto a fresh branch and land that instead.
  - Learned on #209 (#2134).

- **Several sessions merging into one `main` make each other's CI stale.** When three sessions
  merged in turn, each merge left the others' green runs out of date (AGENTS.md: CI must have run
  after the last merge to `main`). #2061 and #2068 each spent two or three 25-minute CI rounds
  chasing `main`.
  - Do: have one coordinator hand out a merge slot, one PR at a time. Merge on `tools/test --fast`
    run on the PR merged with the current `main` when that saves a CI round, and say so on the
    PR.
  - Do: tell every worker you start, takeover workers included, to gate and push but not to
    merge. On 2026-12-11, three takeover workers merged on their own, and #3731 went green four
    times only to find `main` had moved each time. With all merges going through one queue,
    #3731, #3736, #3737 and #3048 landed in a row, one local gate each.
  - Learned on #2061 and #2068, and again on #3731.

- **A merge queued on the merge lock must check `main` again once it holds the lock.** On #2521,
  `flock merge.lock gh api … /merge` waited 25 minutes behind other sessions' landings while
  `main` moved twice. Had it run when the lock freed, it would have merged a head tested against
  an old `main`. The first attempt was stopped by hand.
  - Do: inside the lock, compare `main` with the head (`gh api repos/…/compare/<main>...<head>`
    must be `ahead` or `identical`), and merge only then. Pass the tested head's SHA to the merge
    call. Otherwise merge `main` in, rerun the gate and queue again.
  - Learned on #1780 (#2521).

- **Don't commit a generated file that every feature PR regenerates.** Under the first §6.9, each
  feature PR committed the feature map's `probes.tsv` and rendered table. With five slices
  running, every merge to `main` made the other open PRs conflict in both files, and #358, #352,
  #364 and #359 each needed an extra merge round and CI run within an hour.
  - Do: commit only the hand-edited source (here a row in `features.toml`), and let CI generate
    the rest and check it, publishing the result as an artifact or an issue body. A merge driver
    cannot regenerate data that needs a build, and `merge=ours` keeps it silently stale.
  - Rule: DECISIONS §6.9. Learned on #366.

- **A shared draft clause gives weak evidence for individual features.** The feature map cannot
  assign examples from a clause cited by several rows. Pick conformance cases that exercise the
  specific feature and include its known gaps where possible. Run `feature-map measure` to check
  the cases and their host-specific expectations before using their pass rate on the map.
  - Learned on #2192.

- **A runtime fixture can measure several behaviors in one execution.** Give independent
  outcomes stable names and keep the fixture's compile, exit and stdout checks. Count the
  named outcomes in the map while scheduling the program once. A program that fails before
  it reports an outcome supplies no evidence for that check.
  - Learned on #2712.

- **Keep blocked probes visible when a host cannot build their fixture.** Compare the failure
  with the same test on `main`, then record the tracked host-specific expected failure. The
  coverage report retains the probe names and reports that they did not run. The conditional
  temporary unwind fixture needs Darwin exception lowering and Mach-O handler linking
  (#1930, #72). Learned on #2727.

- **Check expansion patterns and their concrete instances.** Concrete element types determine
  which `if constexpr` arm survives, while non-dependent errors belong to the pattern.
  - Do: check a type-dependent discarded arm, a non-dependent error, and a nested expansion
    in the discarded arm. Learned on #325.

- **Call the closure when checking a draft example of pack capture.** A function template that
  only defines a closure does not exercise initializer replay or the expanded call arguments.
  Use the empty and nonempty specializations. For a move init-capture, make the move constructor
  observable so a simple copy capture fails the same test. Learned on #350.

- **Verify each generic lambda form independently.** The pinned formation example groups
  an abbreviated parameter, a written template head and an explicit object parameter.
  Keep all three declarations together in the draft test. Use separate invocations
  for the supported forms and the explicit-object form to identify which behavior fails.
  - Learned on #2362.

- **Replay enclosing pack extents with generic lambdas.** The lambda's call operator has no
  slots for the enclosing function's parameter pack. Its `sizeof...` needs the bound count and
  the pack's lexical depth. Keep the extent through nested replay so a nearer ordinary parameter
  can still hide it. Learned on #1127.
  - For element uses, declare the elements again as locals of the enclosing context and map
    them to the closure's fields in the frame's `captures`. A first version bound the pack to
    the fields, as an init-capture pack is, and lost unevaluated uses (`decltype(a)...`) of a
    pack the lambda does not capture. Rebuilding the definition's state keeps both.

- **Render the website treemap from the same layout as the README.** A second layout flattened
  the chapter blocks and dropped their coverage labels. Generate the linked SVG with the site's
  feature data and let the browser add tooltips and filter dimming. This keeps links and labels
  available before the script runs. Learned on #2209.

- **Keep the measured draft map online while its replacement builds.** A push can reach Pages
  before the macOS shards publish a matching draft snapshot. Allow the build to finish and hold
  deployment until the generated draft report has every verdict. The completed CI run triggers
  Pages again. Learned on #2712.

- **Re-run a reported constant-evaluation failure before changing lowering.** A record capture
  still used a copy into a closure member. The general subobject copy implementation in #2033
  already handled that address, so #1694 needed a regression test and a map update.

- **Verify both sides of a conditional throw in a constant expression.** An escaping throw must
  fail, and the same function must succeed when the throw is untaken. Test local and caller
  handlers separately because the latter also requires unwinding an interpreter call.
  - Learned on #2281.

- **A lambda with a dependent parameter can read an enclosing constant member by value.**
  An independent local value avoids GCC 16's internal error on the original combined
  arithmetic expression and preserves the member's lvalue-to-rvalue conversion.
  - Do: pair the value read with a reference binding to the same member. The binding
    needs capture, so it checks the other side of the odr-use rule.
  - Learned on #2060.

- **Replay both evaluations of a closure passed through a deduced reference.** In #1620 the
  constant assertion and syntax check succeeded while the native call failed. Keep the
  `if consteval` assertion and call the same template with a volatile input in the run case.
  The runtime arm's distinct result checks that its call reaches the captured value.

- **Keep a namespace-scope default argument's closure with its declaration item.** The default
  is bound where it is declared and used at each call that omits the argument. Give its closure
  internal linkage and let the existing item query supply the body. Learned on #2210.

- **Keep closures from the complete-class pass with replayed declarations.** A member default
  is parsed after the initial member item. Register its closure bodies for constant evaluation
  and native emission when the deferred expression is bound. Learned on #2236.

- **Exercise the default feature-map probe command before pushing.** The policy check and
  `measure` both passed while CI's `probe -j 4` crashed before running a probe. Changing
  `--ycxx` to support toolchain discovery left the probe validating the optional argument before
  it resolved its default path. Run the same `probe`, `measure`, `render` and `check --probes`
  sequence CI uses.
  - Learned on #2193.

- **Use the merged string token for cooked literal calls.** Phase 5 already joins the
  encodings, code units and suffix of adjacent string tokens. Pass the array with its added
  terminator and take the length from the decoded units before that terminator is appended
  ([lex.ext], #2202).

- **Use the numeric prefix scan for raw literal calls.** The operator receives the original
  spelling up to the suffix, including digit separators and exponent signs. Use the same
  prefix boundary that classifies the token ([lex.ext], #3227).

- **Supply the declarations a draft example assumes.** The literal concatenation example
  omitted its suffix operators, so both oracles diagnosed the valid control too. A fingerprinted
  harness can provide the missing declarations and preserve the intended rejection. Learned on #2212.

- **Preserve the primary template's defaults in an alias deduction harness.** The illustrative
  allocator differs from the omitted primary's allocator. Keep that distinction, and check that
  the explicit alias and deduced primary calls both compile. Learned on #2242.

- **Resolve ordinary deductions before applying an array bound's type fallback.** Binding the
  bound's type while matching one argument makes the result depend on argument order. Keep the
  bound with its deduction candidate, then convert it to the selected type before comparing
  values. Check both argument orders and an independently deduced conflict. Learned on #1407.

- **Give draft examples the scope their syntax requires.** The lambda return deduction example's
  successful capture-default needs block scope. A reviewed harness can provide it, preserve the
  braced-return diagnostic, and check the two intended return types. Learned on #2239.

- **Give subagents the exact stage-named test command, and commit only after they stop.**
  - A brief to a spec-only test author said `tools/test --cxx clang <path>`. A bare path also
    runs `tools/build`, which started a second build in the session's `build/` and broke the
    session's own build of modules.
  - Separately, `git add tests` while the author was still writing swept two unfinished files
    into a commit.
  - Do: brief with `tools/test --cxx clang core <path>`, never a bare path. Wait for the author's
    report before staging its directory, or stage files by name.
  - Learned on #356.
- **A session cannot run on a model above its parent's.** A session asked to run on Fable
  silently started on Opus.
  - Do: run sessions on Opus and reach Fable through Agent subagents with `model: "fable"`.
  - Now a rule: DECISIONS §6.5.
  - Learned on #1, 2026-11-17.
- **Squash onto the branch's own base, never onto a freshly fetched `origin/main`.** On #234 a
  `git reset --soft origin/main` after a fetch moved HEAD to a newer main while the tree stayed on
  the old base, so the squashed commit also reverted 548 lines of other people's work. Only
  `git diff --stat` before pushing showed it.
  - Do: squash with `git reset --soft $(git merge-base HEAD origin/main)` taken before any
    fetch, or the base recorded at branch creation, then check `git diff --stat HEAD~1` lists
    only your files. Recover from the reflog (`git reflog`) by re-parenting the tree.
  - Learned on #234.
- **Branch from `origin/main`, not the local `main`, in a worktree.** Worktrees share refs, and
  other sessions move the local `main`. On #1825, `git switch -c X main` took a `main` that was
  one merge behind (no #1760). The `<iostream>` error count went up by 36 for reasons unrelated to
  the change, and it took a bisect to see why.
  - Do: `git fetch origin` and `git switch -c X origin/main`. Then check that
    `git merge-base HEAD origin/main` is the commit you meant.
  - Learned on #1825.
  - `origin/main` moves too: another worktree's `git fetch` updates it while you work. Squashing
    with `git reset --soft origin/main` then made a commit that reverted the PR merged in between
    (#1535, while working on #1140). Squash onto the commit you branched from
    (`git merge-base HEAD origin/main` before fetching), then merge or rebase onto `origin/main`,
    and check `git diff --stat origin/main HEAD` lists only your files.
- **Force-push may be blocked in a session**, so rebasing a pushed branch onto `main` fails.
  - Do: merge `main` into the branch instead. History stays readable, and nobody has to approve
    a force-push.
  - Learned on #1.
- **Cross-session messages wait** until the receiving session's current turn ends.
  - Do: send the message and carry on. Don't block on it, and don't resend it.
  - Learned while bootstrapping.
- **GitHub issue comments are the reliable status channel.** A session's transcript may not be
  readable from another session, and its turn summaries are truncated.
  - Do: keep the issue body current, and put conclusions in comments, not only in the session.
  - This confirms DECISIONS §6.1.

- **macOS CI runners are shared by every repository of the account** (five concurrent jobs on
  the free plan). libycxx's hour-long macOS jobs, run twice per push (on `push` and on
  `pull_request`), kept ycxx's PR jobs queued for over an hour.
  - Do: run `push` CI only on `main`, cancel superseded runs with a `concurrency` group, and keep
    macOS jobs short. Count a libycxx PR as about an hour of every repository's macOS capacity.
  - Learned on the α slice (#39), 2026-11-18.

- **Don't stack more than one step on an unmerged PR while main moves under it.** δ (#86) stacked
  four PRs (#123 → #131 → #141 → #144) while #122 reshaped the pipeline under them. Every move of
  `main` cost a merge into each PR in turn. The bottom PR's stand-in layout was rewritten into
  #122's queries, and a test GCC disagreed with had to be fixed at the bottom and carried up.
  - Do: once a PR is up, keep at most one step stacked on it, and start further steps only as the
    base lands. When another session owns a seam you need (here the layout query, #63), build
    against its announced shape, not a parallel stand-in.
  - Do: run the own tests with every oracle (`tools/test --cxx gcc core own`, then `--cxx clang`)
    before opening each PR. The oracle job is what blocks a merge, and one error per reject file
    keeps the two compilers in agreement.
  - Learned on #86. Hit again on #2140: GCC reports a read through a constexpr member function at
    the read inside it, not at the `static_assert`. A direct `g++` run showed the errors but not
    where the harness expected them. `tools/test --cxx gcc <dir>` finds that in seconds.
- **Build on unmerged dependencies in a local integration branch, then cherry-pick.** #24 needed
  #36 and #38 while both waited for CI. A local-only branch merging both let the work build and
  test at once. When they landed, the commits, which touched only #24's files, cherry-picked onto
  `main` with two one-line CMake conflicts.
  - Do: keep your commits free of the dependencies' files, never push the integration branch, and
    agree any shared file (here `ast/nodes.cppm`) with its owner first. Carry the owner's diff
    verbatim, so whichever branch merges second merges cleanly.
  - Learned on #24.
- **A worktree-isolated agent's shell refuses commands it cannot prove are not git.** Loops over
  `$f`, a compiler named by a variable, or several `python3 - <<EOF` steps chained with `&&` were
  refused whole, which cost a retry each on #43.
  - Do: put loops and multi-step edits in a script in the scratchpad and run that one file; use
    `tools/test` with a path filter (`tools/test --cxx ycxx core own/slice`) to compile and run
    a set of tests.
  - Learned on #43.
- **Write the back half against hand-built inputs while its front waits.** #43 needed the parser
  (#52) for any end-to-end run. The back half (function_ir to a running executable) was written
  and tested first, from bodies built the way sema builds them. When #52 landed, the front half
  took one commit, and every slice test passed on the first run.
  - Learned on #43.

- **Parallel sessions file the same gap within minutes.** The macOS ↔ Linux survey filed #652
  ("default target is the host") one minute after a Codex session filed and claimed #651. A
  search for "default target" missed #651, whose title said "host OS and architecture".
  - Do: right before filing, list the newest issues (`gh issue list --state all --limit 30`)
    and search two or three phrasings. If a duplicate slips through, close yours, remove your
    claim, and put what you learned on the surviving issue.
  - Learned on #659.

- **A stacked PR merges into its base branch, not main.** #198 was stacked on #191's branch. The
  coordinator merged #191, then merged #198 without checking its base, so #198 landed in the
  already-merged branch and never reached main. The β epic was closed and the README described
  concurrency that main did not have, until the daemon session noticed (#226).
  - Do: before merging, check `baseRefName` is `main`, and retarget a stacked PR once its base
    merges. After merging, confirm the merge commit is an ancestor of origin/main.
  - Rule: AGENTS.md, "PRs and branches".
  - Learned on #139, 2026-11-18.

- **`gh pr merge --auto` merges at once in this repository.** Auto-merge is disabled for
  yrashk/ycxx, so `--auto` does not wait for checks: #721 merged before its macOS job had run.
  - Do: wait for the checks yourself (`gh pr checks N`), then merge without `--auto`, with
    `--match-head-commit <sha>` so a later push cannot slip in.
  - Learned on #721, 2026-11-22.

- **A draft batch tests the final integration of several PRs.** After each merge the others
  fell behind again. Each "merge main, wait for CI" round took 30–40 minutes, and on a loaded
  host local runs only timed out. #1124 through #1166 took four such rounds.
  - Merge the PR heads onto `main` in order in a scratch worktree. If every merge is clean,
    use a draft PR titled `[do not merge]` to test the exact combined tree. A later PR can mask
    a failure in an earlier prefix.
  - For separate merges, require a green gate for every exact prefix, each against the
    then-current `main`. Recheck the base and head before every merge and use
    `--match-head-commit` for the tested head. Retest if either changes. After the last merge,
    check `git diff --stat <batch> origin/main` to confirm the final trees match, then close the
    draft and delete its branch.
  - A single authorized combined PR can use the gate for its exact combined tree against
    current `main`.
  - Put a test expectation update that needs two PRs in the last PR. Test that prefix with
    both changes present and require the earlier prefixes to pass with their own expectations.
    #1209 found the `temp.friend-3` XPASS, which needs both #1194 and #1204.
  - Learned on #1165 and #1209, 2026-11-24.

- **Read the jobs behind a green or red status.** The hourly sweep looked only at PR checks, so the
  nightly failed on at least six nights unnoticed (#1331). A red CI run on `main` had skipped the
  macOS tests, because a step before them got a 502 (#1356); it was first reported as "the tests
  passed". #1303 was green while a destructor silently never ran.
  - Do: check the nightly in each sweep, and read the failing step and what was skipped after it
    (`gh run view N --json jobs`) before saying what passed. Mark a green PR with a known P0 as a draft.
  - Learned on #1331, #1356 and #1303.
- **A merge pass cannot see review state, so state it in the PR body.** Asked to merge "green PRs
  with complete reviews", a pass over 27 open PRs found four with no review on record (#1912,
  #1917, #1838, #1732), and several Codex PRs whose "review" comments said gates were still pending.
  Telling these apart took reading every body, review and comment, then running reviews before
  merging. One of them, #1838, had a P2 that rejects code `main` accepts. Three PRs were merged
  meanwhile before their reviews came back.
  - Do: end each PR body with one line that a merger can check at a glance, updated when it changes:
    `Review: <reviewer>, <sha>, none at P0–P2` or `Review: <reviewer>, <sha>, P1 open (<link>)` or
    `Review: none yet`. The sha is the head that was reviewed. A later push other than a merge from
    `main` makes the line stale. A PR without the line has not been reviewed.
  - Do, when merging: read that line and the head sha, not the green checks. Merge only PRs whose
    review covers the current head, after a green run on the exact tree (see the draft batch lesson).
  - Learned merging #1912 through #1474, 2026-12-01.
- **Changes made after the review carry the next bug.** On #1303 each narrow review of a post-review
  fix found a P0 or P1. One of a hand-resolved merge found a P0 that, by its reading, was there before
  the merge, so earlier reviews had missed it.
  - Do: limit such a review to the new diff, have it probe with programs on the built binary, keep
    the probes, and rerun them on the fix. Agree a stop rule first: a new P0 or P1 in a fix is
    reverted or diagnosed, not patched and reviewed again. Whether this binds everyone is #1357.
  - Learned on #1303 and #1166.
- **Old worktrees' builds fill the disk.** A full build is nearly 4 GB, and one checkout's worktrees
  held about 174 GB of them on 2026-11-25, mostly merged and unchanged. #1303's build stopped with
  "No space left on device".
  - Do: check `df` before a new full build, and reuse a build directory. A rule for cleanup is #1357.
  - Learned on #1303.

- **Commits pushed to a PR's branch after it merges never reach main.** #233's Apple-ABI change
  was pushed to `claude/byvalue-116` after the coordinator had merged #233, so it never reached
  main (the same trap as #198, from the other side).
  - Do: before pushing to a PR's branch, check that the PR is still open
    (`gh pr view N --json state`). Once it has merged, start a fresh branch from main for anything
    new, even a follow-up to the same issue.
  - Make the check gate the push: `[ "$(gh pr view N --json state -q .state)" = OPEN ] && git push`.
    `gh pr view … -q .state && git push` only prints the state and pushes anyway; that pushed to
    #753's merged branch, and the commit had to move to #770. It happened again on #921 (#842),
    whose review nits had to move to the next PR.
  - The coordinator's sweep also checks every merged PR's branch for commits that aren't on main.
  - Rule: AGENTS.md, "PRs and branches".
  - Learned on #116 and #230, 2026-11-18.

- **A PR green on yesterday's main can break today's.** #250's CI passed and it merged with
  #243 without a textual conflict. Merged, #243's concepts test failed: #250 made every unknown
  `__builtin_` name "not supported yet", and #243 treats "not supported" as a hard error inside
  a constraint. Two more PRs that day had CI from before a sibling touching the same files
  merged.
  - Do: before merging, if `main` moved after the PR's last CI run, run `tools/test --fast` on
    the PR merged with `main` (a scratch worktree, `git merge origin/main`), and merge only if it
    passes and `main` has not moved again.
  - Rule: AGENTS.md, "PRs and branches".
  - Learned on #229, 2026-11-19.

- **A new deduction or template mechanism meets the old features in the review.** Both P0s of
  #334 (`auto`) were interactions: a return in a discarded `if constexpr` branch deduced the
  type, and `&` of an overload set reached deduction and crashed. The P1s were the same kind
  (a member of a class template named in its definition, a variable template's dependent
  initializer).
  - Do: before the review, run every new deduction through discarded statements, overload
    sets and their addresses, the current instantiation's members, and a template's definition
    versus its instantiation, and give each a test.
  - The same held for lambdas (#280, #281): the P0s and P1s were odr-use of constants, arrays of
    classes, a plain lambda inside a generic one, and a generic lambda calling a function
    template. Do: combine the new construct with each neighbouring one it can nest in or call
    (lambdas in templates and templates in lambdas) before the review.
  - Learned on #279; confirmed on #280 and #281.
- **Generic lambda replay needs the block's enumerator imports and their depths.** A `using enum`
  declaration is visible in the lambda's definition even when its call operator is instantiated
  elsewhere. Save the enumeration and its scope depth in both the live closure metadata and
  the AST record used to reconstruct it. Exercise a closure called after leaving its definition
  scope and an inner import that shadows an outer enumerator.
  - Learned on #1744.
- **`tools/test <paths>` with no stage name runs every stage, `build` included.** Meant to
  check a few tests in a fresh worktree, it started a full build there.
  - Do: name the stages, as in `YCXX=<binary> tools/test core own/pp/x`, or `policy` alone.
  - Hit again on #218, with oracles (`--cxx clang`): it built beside a background `tools/build`,
    and two Ninja runs in one directory broke a module ("imports must be built before being
    imported"). The rebuild cost 15 minutes on a loaded machine. Oracle runs need no build either.
  - Hit again on #309: a test-writing subagent's oracle run built for 37 minutes beside the
    implementer's build. Give a test author's brief `tools/test --cxx clang affected <path>`.
  - Hit again on #259: `tools/test --cxx clang own/x` built beside a background build, and the
    build stage's CTests then failed 9 timeouts that all passed alone. For a binary other than
    `build/bin/ycxx`, set `YCXX=<path>`.
  - Learned on #659.
  - Rule: AGENTS.md, "While working".
- **A reviewer running your binary blocks your rebuilds.** On #337 the reviewer probed with the
  worktree's `build/bin/ycxx`, so the next step could not be built for 15 minutes.
  - Do: build the next step into a build directory in the scratchpad
    (`YCXX_BUILD_DIR=<scratchpad>/build-b tools/build --no-tests`, about 30 s from a warm cache) and
    run tests with `YCXX=<that>/bin/ycxx tools/test --state <scratchpad>/state-b …`.
  - Learned on #337.
- **Editing sources during `tools/test --fast` spoils the run.** On #218 two fast runs were
  stopped, about 15 minutes lost, because a source edit landed while their build stage was
  compiling the same build directory: the result would not have described any commit.
  - Do: commit, start the fast run, and spend its 10 minutes on documents, issues and the PR body.
    To keep coding meanwhile, build into a scratchpad build directory (the entry above).
  - Stopping a `tools/test` that waits on a running `tools/build` in the same directory leaves
    half-built modules ("failed to read compiled module"). Let the build finish, then rebuild.
- **`clang++` on this Mac is Apple's, not the oracle.** On #338 a mangling difference seen with it
  was "fixed" to match, and a 6-minute rebuild later Clang 23 turned out to agree with the old name:
  Apple Clang numbers substitutions after a `<closure-prefix>` differently.
  - Do: compare symbols with the toolchain's Clang (`~/.local/share/ycxx/toolchains/llvm-*/bin`),
    the one `tools/test --cxx clang` runs. Learned on #338.
- **A loaded machine can cause timeouts in the fast gate.** On #330, with other sessions
  building and load averages of 120–250, two fast runs failed. The CTests had 10 s executable
  timeouts, `daemon.trace_tui` has a 2 s budget, and draft tests that include `<iostream>` have
  a 60 s timeout. Every one of them passed on a re-run. About an hour went to re-running and
  checking.
  - Check `uptime` first. To isolate a timeout, rerun `ctest --test-dir build -R '<names>'`,
    then `tools/test failed affected core` to skip the rebuild. A test that times out only under
    the driver may be waiting in the daemon's queue. `YCXX_DAEMON=0 /usr/bin/time -p build/bin/ycxx …`
    shows its own CPU time. Require the exact merge candidate to pass its gate under suitable
    load or in CI.
  - Learned on #330.
  - Learned on #218.
  - Hit again on the merge checks of #1124, #1131 and #1129, at load 16 to 87. Each time the build
    stage's six timed-out CTests passed when run alone. At load 87 every stage timed out, and
    CI on a head containing `main` became the combined test.
  - Rule: AGENTS.md, "While working".
  - Load is not the whole cause. The 10 s program timeouts (`unit.policies_*`) also failed whole
    gates of #1294 and #1306, one of them started at load 5. #1295's and #1304's gates passed on the
    same Mac the same day. #1123 measured about 10 s for the first launch of a new executable: macOS
    assesses each new one unless the launching app is listed under Developer Tools
    (docs/BUILDING.md, "macOS: slow first launch of new binaries").
  - On #296, at load 14, the first launch of a trivial program took 20 s, so the daemon
    compatibility groups (20 s run timeouts) failed in functions the change did not touch. Do: time
    a fresh trivial program first; if it is slow, apply the BUILDING.md fix or check new daemon
    functions on their own with the run timeout raised.
- **Search open PRs for a feature before implementing it, even inside a broader batch.** #1416
  implemented placeholder constant template parameters for #1244, with a comment on #286. Twelve
  hours later, #1533 implemented bare `auto` parameters a second way as part of a compatibility
  batch: it kept the `auto` placeholder as the parameter's type, while #1416 gave the parameter
  its own position as its type. #1533 merged first. Merging `main` into #1416 then meant choosing
  one representation, moving #1533's GCC array-bound rule onto it, and deleting #1533's code
  paths. Those paths could no longer match a parameter, though the merge itself was clean.
  - Do: before writing code for a language feature, run `gh pr list -R yrashk/ycxx --search
    '<feature>'` and read the feature's issue comments. If another PR has it, build on that PR
    or leave the feature to it. On a merge that brings in a second implementation, keep one
    representation and move the other's mode-specific rules onto it. Delete the paths that no
    longer apply, and say so in the PR.
  - Learned on #1244.

- **Unshallow the clone before merging `main` into an old branch.** A session's checkout had
  only the last 50 commits. Merging `main` into #1838, a week-old PR, found a wrong merge base and
  produced 30 conflict blocks. After `git fetch --unshallow origin` the same merge was clean.
  - Do: run `git rev-parse --is-shallow-repository` before refreshing a PR. If it prints `true`,
    run `git fetch --unshallow origin` first, and check that `git merge-base` names a commit the
    PR branched from.
  - Learned on the pr-refresh of #1838.

- **Two PRs for one language form conflict in their mechanism, not their text.** #1692 replayed a
  class-template member's type to evaluate `Buffer<N + 1>`. #1748 landed `VDep*` forms that
  evaluate the same argument. The merge conflicted on the same type-kind and parser slots, and only
  the record projection `Buffer<size<N>.extent>` still needed #1692.
  - Do: as above, search open PRs for the form before landing a second mechanism. When refreshing
    the older PR, run its tests on `main` first to see which part is still missing.
  - Learned on #1657.

- **Refresh another branch with main without checking it out.** While the worktree built #1930,
  #2557 had to take main before it could join the merge train. A checkout would have stopped the
  build and touched every changed file's timestamp, forcing a rebuild of both branches.
  - Do: `git merge-tree --write-tree <branch> origin/main` prints the merged tree, or the
    conflicts. Then `git commit-tree <tree> -p <branch> -p origin/main -m ...`, `git branch -f
    <branch> <commit>` and push. Check the new commit's author and committer as for any other.
  - Learned on #1930.

- **Search open XFAIL reasons for the bug before reducing a header failure.** On #2453,
  `istringstream >> int` failed because operator expressions considered only the left operand's
  own member operators, not a base's. The same bug was already filed as #1426 nine days earlier
  and cited by an XFAIL in `tests/own/using-member`; the reduction rediscovered it from scratch.
  The fix (qualified lookup of `operator@` in the class, [over.match.oper]/3.1) closed both.
  - Do: before reducing, grep the XFAIL and `Not yet:` lines for the construct
    (`grep -rn "XFAIL.*base" tests/own`, `grep -n "Not yet" STATUS.md`), and reuse the issue.
  - Learned on #2453.

- **Wait for CI jobs by their exact names.** The merge train waited for a PR's Linux CI with a
  loop that matched job names by prefix. `linux-x86_64 oracles` finished first, the loop reported
  the PR green while `linux-x86_64` and `linux-arm64` were still running, and only a second look
  at the check runs kept the PR out of a train it had not earned.
  - Do: select check runs with `.name == "linux-x86_64"` (one test per required job), and stop
    waiting only when every selected job has a conclusion. Print each job's conclusion with the
    result, so a wrong selection shows.
  - Learned on #209 (#2601), while reducing `<mdspan>` for #340.

- **Name independence does not discard a local variable.** Keep a distinct local slot for
  each automatic `_` so every initializer runs. Record lookup ambiguity with the binding,
  since replay of an enclosing block can preserve only the innermost declaration of a name.
  - Learned on #2290.

- **The train gate must run the CTests of every area the train touches.** #2502 asserted the
  exact terminal stderr of a failed project build. #2658, already on `main`, appends a
  `Build failed · <target>` summary to that stderr. Each PR was green on its own base. The train
  gate ran `tools/test --fast` and core draft, which leave out the `daemon` CTests, and so it
  merged a red `daemon.project_rule_package`. Four PRs that merged `main` then failed on it.
  - Do: gate each train with `ctest -L daemon` as well as `--fast`. When a test compares a whole
    output stream, compare the part it is about and let output added by other features follow.
  - Learned on #2687.

## Working with Fable subagents

- **Agree the contract between parts before splitting a design.** #1's engine part and C++ part
  were briefed separately. The C++ part then needed a capability the engine part had never heard
  of (contextual queries with verifying traces). That cost a full reconciliation round, and later
  rounds found more P0s at the same seam (what a context is, what a trace holds).
  - Do: before fanning out, have one subagent write the interface between the parts (shared
    vocabulary, key shapes, what each part may assume of the other). Give it to both.
  - Learned on #1.
- **Two subagents must not edit one file at once.** Splitting a design into parts with one
  subagent each works well. Parallel edits to the same file are still risky.
  - Do: give each part its own file. On #1 the second part was extracted to a scratch file,
    edited there, and spliced back by the session. Splice after both parts are final, and relay
    decisions that cross parts through the session, explicitly.
  - Learned on #1.
- **Point subagents at files, don't paste.** Review findings, the current text of a part, and
  probe results went to subagents as files in the scratchpad, with a short brief naming which
  items are theirs. Briefs stayed small, and two agents could share one list of findings.
  - Learned on #1.
- **Probe the toolchain before briefing a design question that depends on it.** For the switch to
  coroutines and `std::execution` (DECISIONS §3.2), five minutes of GCC 16.2 probes went into
  the brief. They covered reflection-derived hashing, contracts, coroutines, `import std`, and
  the fact that libstdc++ lacks P2300 senders, which have to come from libycxx. The brief then
  rested on facts, not guesses.
  - Learned on #1.
- **Review rounds can go on indefinitely.** The query-engine design went through three review
  rounds, and each one found a new layer. Most P0s in rounds 2 and 3 were in text that the
  previous round's fixes had *added*: each fix brought in new mechanism, which had its own gaps.
  - Do: run another round while a review finds P0 or P1 issues. When a round finds only P2
    issues, fix them in the same commit and stop. Open issues for deeper questions the review
    raises, instead of reopening the design.
  - Ask for the smallest fix that closes each finding, not a redesign.
  - Have the verifier check the fixes and the diff, not the whole document again.
  - Review the assembled document as soon as it is assembled. Seams between separately written
    parts are where most P0s were.
  - Seeded on #1. Revise this entry if it proves wrong.
- **Run spikes in parallel with the design subagent, and start them first.** On #3 the spikes
  (a toy e-graph, solver builds) ran on Opus while Fable drafted. Their results changed the
  draft's numbers (exact ILP extraction stops being practical near 1,000 e-nodes, not 2,000
  nodes), so the decision subagent should have the results, or be told which claims wait on them.
  - Do: brief the decision subagent to ask for a decision record (decision, reasons, rejected
    alternatives), not prose, and to mark claims that wait on a spike. The session writes the
    prose (DECISIONS §6.5).
  - Learned on #3.

- **Ask Fable for a terse decision list, and do the writing yourself.** On #2 the first brief asked
  for a 3,000-word drafted part; mid-run it was redirected to "decision, reason, rejected
  alternatives, one or two lines each". The decision lists (about 1,700 and 2,100 words) were
  enough to write the document from, and gaps were cheaper to spot in them than in prose.
  - Do: brief Fable for numbered decisions with reasons and rejections, plus "what other parts
    must assume". Push back on gaps with a short follow-up to the same agent. Now a rule:
    DECISIONS §6.5.
  - Learned on #2.
- **Write the interface first, then one brief for the rest.** #2 gave the handle vocabulary and
  core decisions to one Fable brief, then everything else to a second brief that took the first
  as its contract. The second brief's findings against the first were all local fixes, and there
  was no reconciliation round.
  - Learned on #2.
- **Merge `main` just before the final review when sibling designs are running.** #3 was accepted
  while #2's review ran, and #2's debug-info section then had to be re-aligned after the review.
  - Do: before the one independent check, merge `main` and read any newly accepted design that
    shares a boundary, so the check covers the reconciled text.
  - Learned on #2.
- **Ask the reviewer for a failing example and the smallest fix per finding.** #2's single
  independent check found 9 P1s; every one came with an example and a local fix, so all 24
  findings were fixed in one commit and the second check covered only the diff.
  - Learned on #2.

- **A reviewer subagent in your own worktree collides with you.** On #40 the reviewer's
  temporary probe edits showed up in `git status` mid-commit, and switching branches under it
  changed what `HEAD` meant for its second pass.
  - Do: give a reviewer a commit SHA, not `HEAD`, and `isolation: "worktree"` when it may edit
    or build; otherwise don't switch branches until it reports.
  - Learned on #40.

- **Brief a plumbing design with the real invocations, not only the principles.** On #83 the
  decision brief described `make -j` in general. The one review then found a P0 and three P1s in
  invocations it never listed: recursive make running the same command line in two directories,
  a link reading `.o` files that the build keeps rewriting, `echo | c++ -E -` probes, and
  `SOURCE_DATE_EPOCH` next to clock-timed requests.
  - Do: list concrete command lines and event sequences in the brief (working directories,
    response files, stdin, environment, what the build writes where), and ask the subagent to
    walk each one through its decisions.
  - Learned on #83.

- **A subagent that writes files must not share your worktree while you switch branches.** On
  #87 the spec-only test author wrote into the session's worktree while the session parked work
  in WIP commits and switched to the PR 1 branch for review fixes. Its files were swept into a WIP
  commit, and a failed `cd` left copies at the root.
  - Do: give a writing subagent `isolation: "worktree"`, or don't switch branches until it
    reports. Before a PR, rebuild unpushed history from a soft reset, so stray WIP never ships.
  - Learned on #87.

- **Ask an ABI design check for an executable reference model, and test against it.** For #1780
  step 3, the Fable check came with a small model of the table groups. It reproduced Clang's and
  GCC's tables for 1,228 random hierarchies, and found two places where the ABI text and the
  compilers part ways: the vcall-offset order, and the vcall offsets in construction groups. With
  it, each thunk's vcall position and each construction table could be checked before anything
  was linked against a peer. Separately, a run test's expected trace written from reasoning was
  wrong twice; the trace from a Clang build of the same program was right the first time.
  - Do: when a design question is a layout or table rule, ask for a model that prints the
    compilers' answer for random inputs, and keep it as the test oracle (not committed, unless it
    is rewritten as a project tool). Take a run test's expected values from an oracle build.
  - Learned on #1780.

## Bureaucracy loops

- **A design document became a loop.** The query-engine design (#1) grew to 31,500 words over
  seven rounds of pushback and three reviews, plus repeated relays between two subagents. Each
  round's fixes added text, and the next round found new problems in that text.
  - Do: write decisions, reasons and rejected alternatives, nothing more.
  - Do: settle mechanism questions in the spike, not in prose.
  - Do: stop reviewing when a round finds no P0 or P1 issues (DECISIONS §8.6).
  - Learned on #1.

## Toolchain

- **Keep shared lexical checks at the lexer boundary.** Importing the full pipeline into the
  project planner for module-name validation made bootstrap GCC fail while instantiating
  `basic_ifstream`. Share the spelling check through the existing lexer import and use the
  same check for the manifest and compiled-interface reader. Learned on #2904.

- **Run oracle programs against the pinned GNU library.** On #3714, Clang 23 compiled the
  header-used programs against the system GCC 13 library and rejected `<print>`, `<flat_map>` and
  `std::ranges::to`; GCC 16.2's programs then failed to start, because the loader found the older
  system `libstdc++.so.6`.
  - Do: give Clang `--gcc-toolchain=<pinned gcc-16.2.0 prefix>`, and link oracle programs with
    `-static-libstdc++ -static-libgcc` (`tools/header-sweep --cxx gcc|clang` does both).
  - Learned on #3714.

- **Reduce a sweep failure past its first diagnostic.** In the header-used sweep, `<algorithm>`,
  `<iterator>` and `<span>` stopped at "no matching function", a failed `static_assert` and "no
  matching constructor". Probing the iterator concepts one by one on `std::vector<int>::iterator`
  showed one cause behind all three: postfix `operator++(int)` on a class (#3215).
  - Do: when a library entry point rejects a standard container, assert the concepts it needs
    (`weakly_incrementable`, `range`, ...) and then their parts, before filing per program.
  - Learned on #3714.

- **A sweep diagnostic at a use can come from a header's member, and a line reducer finds it.**
  The `<generator>` program failed with `'=' is not supported yet` at `co_yield a;`: the cause
  was `__gen_promise_base* __root_ = this;`, a default member initializer of a class template
  replayed by its implicit default constructor (#118). Its later `'iterator' is an incomplete
  type` survived several hand-written reductions of the class's shape.
  - Do: copy the header into a scratch include directory that `-I` puts first, copy the
    compiler binary aside so a rebuild cannot change it mid-run, and delete line chunks while
    the same single diagnostic remains. Then rewrite what is left without the library.
  - Learned on #3714.

- **Match the release flags when a module consumer reports a warning.** GCC 16 diagnosed
  an uninitialized result after inlining floating-literal type selection at `-O3`. The
  Dev build suppresses this warning class and passed the runtime cases.
  - Do: first compile the affected implementation unit with the failing release flags,
    keeping its module inputs, then confirm that the fix removes the diagnostic there.
  - Learned on #2302.

- **Check the violation before the runtime terminates.** With enforce contracts, a replacement
  handler can check the assertion kind and source location and exit with a test result. This
  distinguishes a call to the handler from an early trap. GCC diagnoses a manifestly
  constant-evaluated violation at the predicate, so give its diagnostic a separate line
  expectation from a diagnostic at the constant initializer. Learned on #2308.

- **`gdb` on the `Dev` build finds which entity a check reads.** On #2156, a constrained
  special member's `requires fast` failed with "not usable in constant expressions" while
  `static_assert(fast)` in the same class passed. Reading code did not show why. `gdb` showed
  it in minutes: the `Dev` build (`-O1 -g1`) has line tables but no locals, and its module
  functions are named `Program@ycxx.parse::…`, so `break Program::member_value` fails.
  - Do: run `YCXX_NO_DAEMON=1 gdb -batch -x cmds --args build/bin/ycxx cxx t.cpp -o t`, break by
    `file.cppm:line` or by the address `break` prints, and use `commands … printf "%u\n", $rsi`
    on the entry address to print the first `EntityId` argument. Comparing the ids that
    `lazy_member` registered with those `member_value` read showed that the atom found the
    template's member (9), not the specialization's (15).
  - Learned on #2156.

- **A GCC or Clang object for a freestanding ycxx link needs its flags chosen.** On #400, linking
  GCC's and Clang's objects with `ycxx -nostdlib` took five rounds, each ending on a different input
  ycxx's static linker refuses:
  - `-fno-pie` code carries `R_X86_64_32`.
  - Unwind tables of COMDAT code relocate against the group's section symbols from `.eh_frame`.
  - Ubuntu's GCC 13 marks IBT and SHSTK, which the generated startup does not.
  - Clang adds `.llvm_addrsig`, and Ubuntu's Clang 18 an empty `.linker-options` (#489).
  - Do: build such peers with `-fpie -fno-exceptions -fno-asynchronous-unwind-tables
    -fno-stack-protector -fcf-protection=none`, and Clang's with `-fno-addrsig`. Skip a Clang
    older than the Clang 23 oracle, as `unit.linux_exit_runtime` does.

- **A build killed in the middle leaves a module that does not match its importers.** On #368 a
  background `flock … tools/build` ran under a 10-minute background time limit. It waited for the
  shared lock, then the limit killed it in the middle of the build. The next build failed with
  "module 'ycxx.pipeline' CRC mismatch". Rerunning the build under the lock repaired it.
  - Do: start a background build or gate with the longest time limit, since the lock wait counts
    toward it. After a killed build, rebuild before reading any error.

- **A discarded ELF section can still have mapping symbols.** On #3452, Clang's AArch64
  relocatable had a local `$d` symbol in `.comment`. Reading its section and symbol tables together
  identified why the object failed before linking. `-fno-ident` removed that section and isolated
  the failure in the reader.
  - Do: compare the section and symbol metadata with and without producer identification. Check
    that relocations to any discarded symbols still fail.

- **An LSDA without a call-site row terminates `pthread_exit` too.** On #1991, frames whose cleanups
  ycxx does not model (constructors, partly built aggregates) got an LSDA with no rows so that an
  exception would terminate there. GCC's personality terminates forced unwinding the same way, so
  a thread that called `pthread_exit` through such a frame aborted with "terminate called without
  an active exception". GCC itself does this only for noexcept functions, where the standard asks
  for it.
  - Do: give a terminating LSDA only to noexcept functions and destructors. Leave the other
    undescribed frames without an FDE, as x86-64 Linux does. A test that only throws does not catch
    this, so test `pthread_exit` through any frame kind you change.

- **A terminating LSDA names the C++ personality, which a C link does not have.** On #1931,
  describing x86-64 Linux frames gave every noexcept function an LSDA. A `gcc` link of a ycxx
  object without the C++ runtime then failed on an undefined `__gxx_personality_v0`
  (`unit.linux_compile`), for functions that only call noexcept functions. GCC and Clang give such
  a frame no LSDA. The first fix still failed: irgen got the unit's nonthrowing functions only for
  functions with landing pads, so every other call looked as if it might throw.
  - Do: give a noexcept frame a terminating LSDA only when its body may raise an exception
    (`irgen::FunctionIr::throws`), and give irgen the nonthrowing functions for every frame that
    flag decides. After changing which frames are described, link a ycxx object with the C driver.
  - Learned on #1931.

- **The ELF writer's LSDA check knew only the shapes that existed.** On #2454, the first object
  with class handlers failed to write: "invalid ELF int handler type cell relocation". The writer
  validated a 0x9b LSDA as exactly one `_ZTIi` entry. Once that passed, the link failed with
  "@N has no symbol name": the handler's `type_info` reached the LSDA only, and the symbol table
  is built from `references()`, which did not list the type table. Each fix took a full build to
  find.
  - Do: when an LSDA, CIE or FDE gains a new shape, grep `src/obj/elf.cppm` for the checks on
    it and `src/pipeline/back.cppm`'s `references()` for the symbols it names, before the first
    build. Check type-table entries by position (filter k at `ttype_end - 4k`), not by name.
  - Do: when a refusal's text or an op's operands change, grep `tests/unit` for the old text and
    op spelling (`tests/unit/pipeline/*.py`, `ir_test.cpp`, `lower_test.cpp` pin them). Four
    unit tests failed only at the pre-push gate.
  - Learned on #2454.

- **GNU ld reads `.rela.eh_frame` in offset order.** On #1991, GCC's link of ycxx's AArch64
  objects printed `error in frames.o(.eh_frame); no .eh_frame_hdr table will be created` for the
  objects with a `zPLR` CIE, and still linked and ran. The CIE's personality relocation had been
  added after the first FDE's initial-location relocation, so it came out of order.
  - Do: add an unwind record's relocations in the order of their fields: the CIE's personality,
    then each FDE's initial location and LSDA. When a peer links ycxx's objects, check its
    linker's stderr for `.eh_frame`, since that warning does not fail the link.

- **`until ! pgrep -f 'tools/build …'` never ends.** The loop's own shell has the pattern in its
  command line, so `pgrep` always finds it. Three such waits ran on after the build had finished.
  - Do: wait for a line the command writes, such as `echo rc=$? >> log` after it and
    `until grep -q '^rc=' log`, or run the command itself in the background and wait for its
    notification.
  - Learned on #1280.

- **GCC's stock contract runtime needs the link driver flag.** Compile and link with
  `-fcontracts` in the system standard-library configuration. The driver adds
  `libstdc++exp`, which contains the default contract handler and its reporter.
  The libycxx configuration gets its handler from libycxx's own runtime.

- **A sandbox command's `/dev/shm` is private to that command.** A compiler built there by one
  command was inaccessible to the next.
  - Do: build and test in the same command when using `/dev/shm`. Copy the binary and test logs
    to the session's workspace before the command exits if another command needs them. Keep the
    build shell alive after a failed check if a retry needs the existing build.
  - Learned on #101 and #407.

- **The managed Linux sandbox can affect daemon tests.** The default sandbox denies Unix socket
  bind or connect, and the sandbox's `/tmp/.git` placeholder can make root discovery pick
  `/tmp` for a test that expects to fall back to its home scope.
  - Run `tools/test --fast` with per-command network access and `TMPDIR=/dev/shm`.
  - Learned on #216.

- **Linux native mixed-object checks need host objects in the linker's supported ELF subset.**
  A GCC allocation provider emitted an unsupported absolute relocation, and a Clang provider
  emitted `.llvm_addrsig`. A constant pointer global also landed in GCC's `.data.rel.local`.
  - Do: build header-free peers with `-fPIE -fno-exceptions -fno-asynchronous-unwind-tables
    -fno-unwind-tables` and add `-fno-addrsig` for Clang. Form a local object's address where it
    is used. Compile a C++ peer's `main` in hosted mode to retain the ELF entry symbol.
  - Learned on #293. The wider object input work is tracked in #390.

- **x86-64 Linux runs on an arm64 Mac go through Docker's amd64 emulation.** The `gcc:16`
  image on this Mac is arm64, so CI's `linux-x86_64` job could not be reproduced locally, and
  x86-64 back-end work waited for CI round trips.
  - Do: build an image once, `FROM gcc:16` with `ninja-build cmake python3 git rsync`, with
    `docker build --platform linux/amd64`. Run it with `--platform linux/amd64`, the worktree
    mounted read-only and a named volume for the build. In the container, `rsync -rlD --checksum --delete
    --exclude /build --exclude .git` the tree into the volume (not `-a`: kept modification
    times older than the build's outputs make Ninja skip changed files when you switch
    worktrees), then run `cmake -S . -B
    /vol/build -G Ninja` and `cmake --build`, not `tools/build`, whose submodule sync cannot see a
    worktree's `.git`. Run CTest fixtures (`ctest -R unit.linux_…`) there. The first build
    took about 25 minutes under Rosetta, and incremental ones take a few.
  - Do: check the image has `cmake`, `ninja` and `rsync` before a long run. The shared
    `ycxx-gcc16-amd64` image has none of them. Build your own image `FROM` it with
    `apt-get install cmake ninja-build rsync python3`; do not retag the shared one. Learned on
    #390.
  - Do: keep the tools in your build volume rather than in an image of your own. Another
    session's `docker image prune` removed a freshly built tools image within minutes on #1929.
    Download the `.deb`s once into the volume (`apt-get install -d`, copy
    `/var/cache/apt/archives/*.deb`), then `dpkg -i` them at the start of each
    `ycxx-gcc16-amd64` run.
  - Do: seed a new volume from a finished session's build volume (mount it `:ro`, `cp -a` its
    `src` and `build` into yours), then rsync your tree over it. Ninja rebuilds only what
    changed. On #1914 that took a few minutes instead of the cold build's 25.
  - Learned on #639.
- **Survey a Release build's warnings in one pass, then fix them.** The first Release build
  (#726) stopped at each `-Werror` failure, and every rebuild under load took 20-40 minutes to
  find the next one.
  - Do: build once into a separate directory with
    `-DCMAKE_CXX_FLAGS="-Wno-error=maybe-uninitialized -Wno-error=array-bounds -Wno-error=stringop-overflow -Wno-error=stringop-overread"`
    and `ninja -k 0`, then list every warning site with its `inlined from … at src/…` chain.
    That build found 9 sites in all; fix them, then build with `-Werror` again.
  - GCC 16.2's false positives at -O3 come in three kinds: `std::optional`'s payload read after
    a check (`-Wmaybe-uninitialized`), and libycxx's in-place `vector`/`string` insert and
    `memchr` paths (`-Warray-bounds`, `-Wstringop-*`; yrashk/libycxx#51). The fix that held was
    a value and a flag instead of the optional. Copying `*opt` into a local after the check did
    not help.
  - Debug hides what -O3 shows: a null `Json*` dereferenced by a test returned null at -O0
    (`unit.lsp`), and a daemon test's edit window, sized for Debug's compile time, closed in
    Release. `daemon.process` now parks the pooled build at a checkpoint (#746). A Release-only
    test failure is a test bug as often as a compiler one.
  - A GCC crash or link failure that a guessed repro misses: copy the intermediate modules
    verbatim and reduce them. #283's trigger was an inline constructor in an *intermediate*
    module, and #46's was a template specialization instantiated in the imported interface.
  - Learned on #726.
- **Use the associated function to check a module lookup witness.** Compile the provider first,
  then check that the importing module can instantiate the call. Remove the associated function
  once as a control and verify that both oracles diagnose the dependent call. This confirms
  that the ordered harness exercises lookup across the module boundary.
  - Learned on #2378.

- **A module conformance row needs the test scope and the landed integration.** A provider graph,
  a source import, a detached interface, and a project-supplied artifact verify different paths.
  Record which path the test used and keep unresolved clause cases tied to their issue. (#2864)

- **An ordered module check needs a diagnostic at the measured step.** The peer expected
  failures for the dependent ADL example also accepted a deliberate error in the first
  provider. Record each peer's required diagnostic location and continue through header-unit
  preparation and the direct-import control. [#3086](https://github.com/yrashk/ycxx/issues/3086)
- **A compiled interface and its object can outlive different dependency edits.** Both
  pinned peers load an old facade after the leaf function body changes. After a signature
  edit, GCC rejects the old facade during import. Clang accepts syntax checking with a
  mapped leaf, while the old facade object still references the old symbol. Test artifact
  admission and the provider object link independently. (#3874)

- **An in-tree package and its consumers need the same `std` module provider.**
  The standalone benchmark target brought its own module flags and dependency
  into the compiler build. CMake generated a second `std` BMI for its
  consumers, and GCC on macOS reported a CRC mismatch when a test also imported
  `ycxx.unit`.
  - Do: pass the compiler's shared options target to the in-tree package.
    Keep the standalone dependency path for external consumers. Compare the
    `std` entries in the generated `.modmap` files when diagnosing a mismatch.
  - Learned on #1414.

- **On the shared build lock, a queued build is cheaper to cancel than to waste.** Sessions share
  one `flock` on the build lock, and on #1724 a build waited behind four others for 20 minutes.
  Editing sources while my queued build might start at any moment risked Ninja recording outputs
  newer than an edit made mid-compile, and waiting for a build of code about to change wasted a
  slot. A `kill` of the queued `flock` was refused as destructive.
  - Do: start a build in the background only after the edits it should test. To change sources
    while it is still queued, stop its background task (TaskStop), check with
    `pgrep -f 'flock .*build.lock'` and `/proc/<pid>/cwd` that none is yours, edit, then queue
    again. Wait for a marker line the command writes (`build-exit=`), not `pgrep`, which matches
    the waiting loop itself.
  - Learned on #1724 and #329.

- **A module import added during a build can miss the dependency scan.** CMake scanned a test's
  imports before an edit and GCC compiled it afterward, so its module mapper lacked the new import.
  - Do: rerun Ninja in the same build directory after changing imports during a build.
  - Learned on #101.

- **An edit saved while its file compiles leaves a stale object that Ninja calls current.** On
  #1787 a second parser edit landed while `parser.cppm` was compiling. The object was newer than
  the source, so the next build did no work, and probes kept failing on code that was already
  fixed.
  - Do: finish editing before you start a build. If you edited during one, `touch` the file and
    build again. Before you debug a fix that "did nothing", check that the object is newer than
    your last edit.

- **Find where an incremental build's time goes with the trace's counts and a sampler's times.**
  On #938 the JSON trace of a 1 MB file had 280k events and doubled the build. Its per-kind self
  times blamed `FunctionSourceQ` for 2 s of CPU after its scan was already gone, because each
  traced cell pays the tracer's own cost. The development machine also runs other sessions'
  builds (load 11–17 on 18 cores), so single timings varied by 50%.
  - Do: take outcome counts per kind from `--trace-engine=json` (what re-executes, and why). Take
    times from `sample <daemon pid> 3` started just before an untraced rebuild, and from wall
    times: min of 5 runs, alternating the base and changed binaries (copy each to a path of its
    own; a daemon is per binary). Check `ycxx ctl status` for memory without the trace's events.
  - Look for O(n) scans of unit-wide values in per-function cells: each looks cheap in a small
    test and is quadratic over a large unit.
  - Learned on #938.
- **Find analysis-order dependence with an oracle before splitting analysis.** On #947 a debug
  check analysed each top-level item in a `parse::Program` of its own and compared its results
  with the whole unit's, over the core suite. It found 32 differences in 23 files: side tables
  filled as items run, read on the assumption that every earlier item had run. Fixing their
  causes took an afternoon; finding them by debugging failing groups would have taken days.
  - Do: before running part of an analysis alone, compare part-alone with whole over the suite,
    and fix each cause where the table is read (analyse what can fill it first).
  - Learned on #947.
- **The oracle finds only what the suite exercises; list per-unit state by hand too.** After #987
  merged, source review found two regressions the oracle and 440 fuzz rounds had not. A typedef's
  `aligned` attribute marked its class's layout uncertain only in the group that saw the typedef,
  and the merge kept the defining group's shape (#992). The once-per-unit template-depth message
  guard reset per group, so two families reported twice (#993). No suite file had either case.
  - Do: when splitting an analysis, list every member that is once per unit (flags, counters) or
    that a later item can change for an earlier entity, and write each one's merge rule down
    (union, first-wins, once), with a test for each that is not first-wins.
  - Learned on #947.
- **Record a recorded question before its loop.** #947's by-name questions were recorded per
  entry they visited. When no item declared the name yet, nothing was recorded, and a group
  missed the declaration added later. The `.incr` suite caught it.
  - Do: record the question, then walk its answer; check a reuse test by disabling one part of
    the verification and seeing the test fail.
  - Learned on #947.
- **GCC 16.2's "Bad file data" can come from a partition's non-exported code too.** On #947, new
  types and code in `src/pipeline/front.cppm` made every importer of `ycxx.pipeline` fail, exported
  or not. Moving them into a module implementation unit (`src/pipeline/groups.cpp`, `module
  ycxx.pipeline; import :front;`, as `src/interp/ops.cpp` does) fixed it.
  - Do: put implementation that importers need not see in an implementation unit.
  - Learned on #947.
- **Template code added to the engine can slow its hit paths without touching them.** #245's
  trace hooks were one branch each, yet `engine_bench` lost 6 ns a fetch hit and 6 ns a root get
  hit. The per-kind `describe` templates instantiated `std::format` in every engine user's unit,
  and GCC then stopped inlining `Hasher::uint` into `cell_for` (it appeared as `.isra.0` calls).
  `inline`, `noinline` on the hooks and forced alignment changed nothing; moving the formatting
  out of line did.
  - Do: for engine changes, compare `engine_bench` in Release against the base commit, taking the
    minimum of ten interleaved runs (the machine is shared). To isolate, build the base's file in
    your build directory. To find the cause, look for calls in the hot function that the base
    inlined (`objdump --disassemble-symbols=…`, then grep `bl`).
  - Do: keep per-kind template code small; put formatting and strings in non-template functions.
  - Learned on #245.
- **`await_resume` runs on the hit path too.** `co_await x` calls `x.await_resume()` even when
  `await_ready()` returned true, so a store put there "where the body resumes" lands on every
  fetch hit. On #274 a memory target set there would have taxed the 41 ns fetch hit; Fable's
  review caught it. Every resumption after a real wait already went through `Settle::resume`.
  - Do: put per-resumption work where the suspension ends (the task that resumes the frame), not
    in the awaitable's `await_resume`.
  - Learned on #274.
- **A missing feature can still have a measured runtime baseline.** Select positive, runnable
  cases on the map and record their expected failures. For coroutines, check completion and
  suspension with observable state. A header or syntax failure alone cannot verify frame behavior.
  - Learned on #2278.
- **macOS's `poll` does not support devices.** It flags `/dev/tty` `POLLNVAL` at once, so a TUI
  that polled the terminal and a socket fell into a blocking read and saw the socket only after
  a key.
  - Do: wait on a terminal with `select`. Drive a TUI in tests with Python's `pty.fork`, a set
    window size, and keys written with pauses; the last frame is after the last `ESC [ H`.
  - Learned on #245.

- **Test a live, incremental model against its batch twin on simulated streams, in every order.**
  #939's live trace tree must end equal to the tree the collector's batches build, whatever order
  events come in.
  - Do: generate engine-like event streams (frames with starts and ends, runs of alike instants).
    Feed each to the real batch path and to the live path, in the engine's order, shuffled and
    backwards, in random chunks. After every chunk, check the incremental bookkeeping (sums,
    depths, folding, the summary) against a recount. At the end, compare everything the view
    shows. Unit tests written by hand missed every bug this found: sums stopping at a subtree
    waiting for its parent, and two folding cases.
  - Do: make the out-of-order path as cheap as the in-order one. Workers' events reach a shared
    buffer slightly out of id order all the time. A whole-parent refold per such event was
    quadratic under a parent of 80k children, and the browser fell 2 s behind a 2 s build. Keep the
    repair local, around the change.
  - Do: guard an index into a container that can be replaced with a contract. A stale index read
    zeroed memory, landed on row 0 by chance, and the mutation test stayed green until
    `contract_assert` made it abort.
  - Learned on #939.

- **Test a terminal UI as a model fed events, and only the terminal around it under a pty.** The
  trace browser's keys went untested while it read `/dev/tty` itself (#245). Moving its state and
  drawing into a model that takes key and mouse events and returns frames of a given size (#635)
  let every click, drag and selection be a unit test against plain-text goldens. A pty test then
  covers only what the terminal does: modes, signals, resize, escape sequences.
  - On macOS a pty's slave is revoked when its session leader exits, so the parent cannot read
    the restored modes. Make the session leader a small process that runs the program as its
    child and prints the modes once that child has died.
  - Key a selection by the cells it covers, never by row numbers: a live feed, a sort or a
    filter moves the rows under it (#636's one P1).
  - Learned on #635 and #636.
- **Trace the signal and its wakeup separately when a PTY resize hangs under ThreadSanitizer.**
  `TIOCSWINSZ` succeeded and the browser got `SIGWINCH` while blocked in `select`. The handler
  wrote to the self-pipe only after keyboard input woke the browser again.
  - Do: follow the PTY request, signal delivery, and self-pipe read and write with `strace -f`.
    Reuse the browser's terminal code and PTY harness in a small instrumented probe. A standalone
    selector without the browser's clipboard path passed even though the integration test hung.
  - Learned on #1375.
- **Show a terminal UI's change as pictures, rendered from a pty.** Polishing the trace browser's
  layout (#1119) needed screenshots at fixed sizes, before and after, for the user to steer.
  - Do: run the program under Python's `pty.fork` with `TIOCSWINSZ` set, send keys with pauses,
    feed the output to `pyte`, and draw its cells with Pillow. Feed only the last frame (from
    the last `ESC [ 1 ; 1 H`); a live build draws thousands, and pyte took minutes on all of them.
    pyte ignores SGR 2 (faint), so map it to an attribute the program never uses before feeding.
  - Copy a rebuilt binary to a new path (`rm` first). macOS kills a binary overwritten in place
    with `SIGKILL` and no output, which looks like a crash.
  - Give a scratch folder a `.git`, and stop its daemon when you replace the binary. The daemon's
    root is the nearest `.git`, so a folder under `/tmp` without one was rooted at `$HOME`, and
    runs hung behind stale daemons of replaced binaries until they were killed.
  - Learned on #1119.
- **Reduce a compiler crash from the build system's exact command, with a script.** A GCC ICE
  under CMake seemed to vanish when re-run by hand. Two things cost about 20 minutes of
  bisecting:
  - The tool shell is zsh, which does not word-split `$CXX file.cpp`. The command never ran, and
    `grep -c internal` printed 0.
  - Importing a BMI with a different `-freflection` setting crashes too, but in a different way.
  - Do: get the command with `ninja -t commands <target>`.
  - Do: drop flags and source lines one at a time in a Python script (`subprocess` with a list).
  - Do: check the exit status of the reduced command, not only the absence of an error.
  - Do: once it reproduces, cut it down to a standalone repro with no libycxx. That repro is the
    bug report, and it shows where the fix belongs.
  - Learned on #4.

- **A contract that fails while its condition holds: suspect the compiler before the code.**
  On #32, a `contract_assert` inside a lambda in a module template reported false while the same
  expression, printed or stored in a local, was true. About 30 minutes went into checking the
  interner before the predicate itself was suspected. Two standalone repros did not reproduce it.
  - Do: when a contract fails against values that look right, evaluate the predicate into a local
    `bool` first. If that passes, it is the compiler: apply that as the `// BOOTSTRAP:`
    workaround and list it in STATUS.
  - Do: print with `std::println(std::cerr, …)` inside the failing function. lldb on macOS showed
    only the `__pthread_kill` frame for a contract abort.
    In `src/pipeline/groups.cpp` (#1934) and `src/parse/item_analysis_members.cpp` (#340)
    `std::cerr` made GCC 16.2 crash in libycxx's `ostream.hpp`, and `import std` exports no
    `stderr`, which cost a rebuild each time. In ycxx's own module units, write through
    `std::fopen("/dev/stderr", "a")` and `std::fputs` from the start.
  - Do: print from inside the predicate itself, with a comma expression such as
    `contract_assert((std::println("{}", (void*)this), pred))`. That showed GCC takes `this` to be
    the closure, and the repro was then three lines. The two guessed repros had failed because
    neither predicate named a member.
  - Learned on #32.
- **GCC 16.2 module bugs that fail silently or late.** A defaulted friend `operator==` in an
  exported class segfaults the importer; `pre` on a function template is silently dropped when
  the template is instantiated through an import. Both are in STATUS's workaround list.
  - Do: test that a contract fires (a violation-handler test, as `unit.engine_contract`), not
    only that it compiles. Reduce a module ICE to two files with `g++-16 -fmodules` first.
  - Learned on #14.

- **A draft example can state its verdict only in the surrounding prose.** The extractor treated
  [cpp.pre]'s alias named `module` example as an acceptance case because its code block has no
  error marker. The prose says it is an invalid preprocessing file. GCC also accepts it in an
  invocation with modules disabled.
  - Do: use the surrounding prose for the expected verdict and compare the peers with modules
    enabled through the ordered translation-unit harness.
  - Learned on #319.

- **Namespace redeclaration checks need the resolved declaration.** A qualified definition
  silently reused a global-fragment entity from named module purview. An export with no
  written `static` silently inherited internal linkage from an earlier declaration.
  - Check the qualified and unqualified paths against the prior entity's attachment and
    effective linkage. Keep same-module and explicit-linkage definitions as controls.
  - Internal linkage keeps its module attachment even when the object symbol has no module
    component. Inherited C linkage does not put a redeclaration inside a linkage specification.
  - CWG 2990 restores the export restriction for redeclarations with explicit linkage as well.
    Check the introducing declaration in spec mode and keep the peer outcomes as controls.
  - Learned on #3437.

- **A class defined inside a coroutine template's body breaks the build** when an object of it
  lives across a `co_await` (an awaitable): GCC 16.2 stores it in the frame type and reports
  `-Werror=subobject-linkage` ("has a field whose type has no linkage") in every importer.
  - Do: define awaitables at namespace scope, as class templates if they need the query's types.
  - Learned on #15.
- **The system linker on a dev Mac can be newer than CI's.** Weak Mach-O definitions in
  `__DATA,__bss` coalesced under macOS 26's linker, but macOS 15's (the `macos-15` runner)
  reported them as duplicate symbols. Clang emits weak zero-initialized data in `__DATA,__data`.
  - Do: when ycxx's objects go through the system linker, emit what Clang emits for the same
    construct (`clang++ -c`, then `nm -m` and `otool -lv`), not just what the local linker accepts.
  - Learned on #124.
- **A zero-fill word that changes with no store: compare it with the file.** On #842 a `__bss`
  word of a ycxx-linked program held garbage by `main`, and lldb write watchpoints never fired.
  The value was the file's bytes at the segment's `fileoff` plus the word's offset (an `nlist`
  entry of `__LINKEDIT`): the chained fixups listed the zero-fill pages, and dyld's page-in
  linking maps every listed page from the file, in the kernel. It also depended on member order,
  since a set-ordered member list moved the word.
  - Do: when a value appears without a store, `xxd -s <fileoff + offset>` the file there first,
    and diff `dyld_info -fixup_chains` against the system linker's output for the same objects.
  - Learned on #842.
- **An executable killed at exec with status 137 says nothing about why.** A linked Mach-O whose
  `ncmds` was one too high passed `codesign -v`, then the kernel killed it before `main`.
  - Do: run `otool -l` on the output first. It reports "malformed load command" and where.
    `dyld_info -fixups -exports -imports` checks chained fixups and the exports trie the same way.
  - Learned on #42.
- **GCC cannot parse `<CoreServices/CoreServices.h>`**: Apple's headers declare blocks (`^`),
  which GCC 16 rejects. FSEvents alone is plain C.
  - Do: `#include <FSEvents/FSEvents.h>` in the global module fragment, with
    `-F<sdk>/System/Library/Frameworks/CoreServices.framework/Frameworks` on that one file, and
    link `-framework CoreServices` (src/daemon/CMakeLists.txt). `<dispatch/dispatch.h>` parses.
  - Do: platform code goes in one module partition per platform, picked by CMake (`:os`,
    `:watch` in src/daemon); the preprocessor policy rules out `#if`.
  - Do: check Linux-only code before pushing, with the CI image:
    `docker run --rm -v "$PWD":/src:ro gcc:16 …`, copying the tree and running cmake and ctest
    directly (`tools/sync-submodules` cannot see a worktree's `.git` from inside the container).
  - Learned on #96/#97.
- **Choose the module partition before starting the build.** The action runner's platform
  helper was added after CMake had produced the active Ninja graph. That build had no mapping
  for its import. On regeneration, an interface partition imported privately was rejected.
  - Do: stop the active build before changing module edges, let CMake regenerate, and use an
    implementation partition for a helper imported only by the primary module.
  - Learned on #1255.
- **Include `<unistd.h>` for `mkdtemp` in host code and tests.** The new publication test found
  the declaration through `<stdlib.h>` on Linux, and the macOS build required
  `<unistd.h>`. The standalone rewrite's in-place staging needs both headers too.
  - Learned on #1329 and #3166.
- **A watcher test that passes at once may not test the race.** The FSEvents test of "an edit
  between the read and the new stream" passed with the replay removed: a stream created "since
  now" still saw an event `fseventsd` had not journaled yet.
  - Do: mutate the code under test, and add the delay that makes the event happen before the race
    window (here, 1 s before recreating the stream).
  - Rule: DECISIONS §5.6.
  - Learned on #96/#97.
- **libycxx deprecates `std::filesystem::path::string()`** (C++26 [depr.fs.path.obs]), and
  `-Werror` turns it into a build failure.
  - Do: use `native_encoded_string()` for file names passed on, `display_string()` for messages.
  - Learned on #42.

- **A contract predicate sees the parameters as `const`** ([dcl.contract.func], P2900's implicit
  const-ification). A `pre` that called `is_void(Interners&, …)` did not compile.
  - Do: give predicate helpers `const&` parameters, and answer them from data that is already
    computed (`types.canon(q)`), not from functions that may intern.
  - Learned on #33.
- **Undo a mutation with the inverse edit, not `git checkout <file>`.** On #337 a mutation was
  reverted with `git checkout src/interp/ops.cpp`, which also dropped the uncommitted fix it was
  testing; only `git status` afterwards showed it.
  - Do: commit (or stash with a tag) before mutating, or undo with the same `sed` reversed, and
    check `git diff --stat` after.
  - Learned on #337.
- **Let a worktree's first build finish before editing its sources.** On #340 the first
  `tools/build` of a fresh worktree compiled some modules before the edits and some after, so it
  failed. With no `main` binary, seeing the new tests fail meant saving the edits as a patch,
  restoring `src`, rebuilding and reapplying. Start the build, write the tests and read code while
  it runs, then edit. If you must edit early, build `main` in its own `YCXX_BUILD_DIR`.
  - On #295, edits made during that build went into the binary meant to show the new tests failing.
    A sibling worktree's binary of `main` served instead: check its commit with
    `git merge-base --is-ancestor`, copy it to the scratchpad, and run it as
    `YCXX=<copy> tools/test …`. Two `cmake --build` runs started in one build directory also
    collide, and one stops with "subcommand failed".
- **A mutation that does not build leaves the old binary under test.** On #647 a mutation
  left a variable unused, `-Werror` stopped the build, and the test passed against the
  previous, correct binary. The "surviving" mutation looked like a test gap.
  - Do: check the build's exit status, not just the test's, after every mutation, and keep
    the mutated code warning-free (`+ 0 * x` keeps a variable used).
  - Learned on #647.
- **A mutation that changes nothing proves nothing.** On #33 the first mutation of
  `usual_arithmetic` (`>=` to `>` on rank) was equivalent for the standard integer types, and the
  suite rightly stayed green.
  - Do: mutate a branch that some test input must take, and check that the suite turns red.
  - Rule: DECISIONS §5.6.
  - Learned on #33.

- **Linux x86-64 run tests can be checked from the Mac without building ycxx in Docker.** Compile
  with the Mac's ycxx (`ycxx cxx --target=x86_64-pc-linux-gnu -c`), then link and run with `g++`
  in the `ycxx-linux-amd64` image (`docker run --platform linux/amd64 -v dir:/w`), or in `gcc:16`
  with `--pull never` where that platform of it is already local (#1153). On #309 this
  ran 13 mixed-object tests in about a minute, against 25 minutes for an emulated build.
  - Learned on #309.
- **Without that image, a freestanding static ELF in `busybox` runs the same tests.** Compile with
  the Mac's ycxx, add a small Clang-built `_start` that runs `.init_array`, calls `main` and exits
  with its result, link with `ld.lld -static`, and run it with `docker run --platform linux/amd64`.
  Rosetta rejects some `.bss` segments ("bss_size overflow"), so a linker script puts `.bss` in
  `.data`. Include a control whose `main` returns 7. No image of several gigabytes is needed, which
  mattered when the disk was full.
  - Learned on #157.
- **Classify by what overload resolution selects, everywhere.** Defaulted special members were
  classified by resolving each subobject's operation, but array elements, implicit moves and
  trivial operations with a written `noexcept(false)` still followed older structural shortcuts.
  An independent review found four P0s there, all where the two disagreed.
  - Learned on #157.
- **A destroying deallocation test needs both a destructor and a competing delete.**
  A count of deallocations alone can miss a call to an ordinary deallocator or an
  early destructor call by the delete-expression.
  - Do: observe the live object when destroying `operator delete` begins and count each
    destructor and deallocator separately. An explicitly global `::delete` with a private
    member deallocator checks where class lookup stops.
  - Learned on #2325.

- **A class record keeps two sets of special-member facts: settle a selection in both.**
  `ClassRec::trivial_copyability` feeds the traits, while `move_usable`, `move_nontrivial` and
  `copy_nontrivial()` feed `trivial_for_calls`, `construct` and `implicit_move_differs`. On #2079
  the new facts left a member's forwarding constructor template "unknown", but the old ones
  called the move trivial: the class passed in registers in spec mode and moving it copied the
  representation without calling the template, which no trait test showed.
  - Do: when one set learns a selection, set the other from it (`move_template_nontrivial`), and
    test the call ABI with a mixed-object run and the move with a run test, not only the trait.
  - Learned on #2079.
- **Deducing a class return type still leaves a result object to initialize.**
  The return path selected a move for an explicit class result and a copy for the same
  result deduced from an eligible name.
  - Do: share class result initialization across both paths. Use a by-value parameter
    to verify move selection and moved-from destruction, since returning a local permits
    eliding the move.
  - Learned on #2359.
- **unkernel's build overrides some of its own environment knobs, and says nothing.** The
  playground image's first build with our warm set (`KW_DISTRO_DIR`) came out with Debian's apt
  warm set and no error: `guest/build.sh distro NAME` sets `KW_DISTRO_DIR` to unkernel's directory
  for the distro, and the Debian `build.sh` assigns `KW_WARM_SCRIPT`, `KW_WARM_FILES` and
  `KW_WARM_EXCLUDE` outright, so `KW_DISTRO_TRACE=1` records apt's commands. The trace of the
  image's tree then booted unkernel's base shell, ran nothing and exited 0, because the image had
  no `kwroot` label.
  - Do: before relying on an unkernel knob, read where its scripts set it, not only where they
    read it. Check the result: build-image fails unless the log reports a warm set, and
    record-warm unless `warm-steps` printed its last line. The build runs the distro's `build.sh`
    directly, and record-warm traces with unkernel's tools outside it.
  - Learned on #1990.

- **A pinned URL can disappear while its bytes still exist.** From 2026-12-04 the playground
  image failed on every push to `main` with a bare `curl: (22) … 404`. unkernel's Debian build
  fetches xwayland-satellite's signed RPM from Fedora's Koji, which had dropped its signed copies
  of the build. The updates mirror still served the same file, byte for byte. The job runs on
  `main` only, so no PR showed the failure.
  - Do: to find the URL behind a bare 404, test the pinned URLs from the build's pins file
    directly. For a file pinned by hash, look for the same bytes elsewhere. `build-image` now puts
    the RPM where unkernel's fetch looks first, from the pinned URL or a Fedora mirror, checked
    against the pinned SHA-256.
  - Learned on #1990.

- **A new builtin rarely needs a new IR operation.** The type-generic bit builtins
  (`__builtin_ctzg` and five more, #468) looked like they needed new `ctz`/`clz`/`popcount`
  widths in both back ends, and the AArch64 back end was held by another session. Built in irgen
  from the existing 32/64-bit `ctz`/`clz`, shifts, `select` and a SWAR sum, they got constant
  evaluation, x86-64 and AArch64 at once. The interpreter evaluates both arms of a `select`, so
  an arm that counts a zero must be given a nonzero operand (`y | (y == 0)`) unless that zero is
  the one the caller must diagnose.
  - Do: before adding an IR or back-end operation, try composing the builtin in irgen from
    operations both back ends already lower; check the zero and overflow cases in each `select`
    arm.
  - Learned on #468.
- **A form that a declaration rejects as unsupported can miscompile as a call argument.**
  `const int& r = {};` reported "ValueInit as a prvalue where a glvalue is expected". The same
  list as an argument for `f(const int&)` compiled and crashed when `f` read the reference. Both
  go through `list_init`. Only the declaration's IR generation noticed the missing temporary.
  Separately, the template half of #329 was first built on `main`, where `list_ics` could not rank
  a list against `const int&` or `std::initializer_list<X>`. #2168 had reworked that function, and
  the work had to move onto it.
  - Do: when a list-initialization form reaches a parameter, run it with a body that reads the
    parameter, not one that ignores it. Before fixing a call path, check which open PR changes
    the functions it depends on (`gh pr list`, then its diff), and stack on that PR from the start.
  - Learned on #329.

- **Reduce a header failure from its preprocessed text, with the syntax kept valid.** On #2533,
  `<valarray>` failed with "'__valarray_indexed' is an incomplete type" at two base-specifiers.
  Hand reductions of the class shapes did not reproduce it, and a line-level delta reduction
  produced a broken file that still matched the message. Two cheap probes found the trigger: a
  bisect of top-level prefixes of the preprocessed source, then replacing one statement. A gdb
  backtrace at `Sema::require_complete` then showed the cycle, with `YCXX_NO_DAEMON=1`, because
  the daemon otherwise runs the compile and the breakpoints never fire.
  - Do: strip linemarkers (`grep -v '^# [0-9]'`), since ycxx rejects them in source. Bisect prefixes
    cut at top-level `}` lines, balancing braces. Require the exact error set when delta-reducing.
    Debug with `YCXX_NO_DAEMON=1`.
  - Learned on #2533.

- **Sweep a platform's compile on Linux before its only CI run.** Turning on landing pads for
  arm64 Darwin (#1930) changed code generation for every Darwin function with a destructible
  local. The macOS job waited over an hour for a runner, and a failure would cost another wait.
  Compiling all 1443 own run tests with `--target=arm64-apple-darwin -c` on Linux took minutes.
  It showed no new refusal: each failure was a missing header or a front-end gap.
  - Do: before pushing a target-specific change that only CI can run, compile the whole own
    suite for that target with `-c` and group the first error lines. Also run its object-level
    unit tests (`ctest -R darwin`), which check Mach-O bytes on any host.
  - Learned on #1930.

- **`tools/test --cxx gcc` tests the test, not ycxx.** `--cxx` names the compiler under test. On
  #1135 and #2542, oracle runs with `--cxx gcc` and `--cxx clang` passed, and read as ycxx
  passing. ycxx had not compiled the new tests at all: one used a block-scope `alignas` and
  `catch (int)`, which ycxx does not support yet. A `PEER:` file was also refused, since peers
  build with `-fno-exceptions` and cannot throw; a thrower from another compiler belongs in
  `unit.linux_local_unwind`'s scenarios.
  - Do: before pushing, run each new test three ways: `tools/test <path>` (ycxx), then
    `--cxx gcc --require-oracles` and `--cxx clang --require-oracles`. Check the report's row for
    the new test in each run.
  - Learned on #1135.

- **A Darwin-only change still moves Linux CI's trace golden.** #2572 changed only arm64 Darwin's
  lowering and frames, so I ran the Darwin and AArch64 tests and skipped `unit.trace`. Linux CI
  failed it: the session's default target is arm64 Darwin, so the golden unit is a Darwin unit,
  and its query tree gained `UnitNonthrowingFunctions` and the `FunctionIr` reads that decide its
  FDEs. That cost a push and a restarted macOS run. In the next slice, a Mach-O object that
  compiled and passed every object-level check still failed in ycxx's own link, which accepts
  cleanup LSDAs only (#72). Linking one gated test locally showed it before CI did. Later, a test
  with a handler that came in from main (#740) was ungated, and failed macOS shard 1 the same way.
  - Do: for a change to a target's pipeline, also run `ctest -R unit.trace` and, when it
    changed deliberately, regenerate `tests/unit/trace/stream.golden` with `--update`. Before
    lifting a `REQUIRES:` gate, link the test for that target with ycxx on Linux, not just `-c`.
    After each merge of main, link its new run tests that throw or catch the same way.
  - Learned on #1930.

- **A policy keyed on an operation that cannot be lowered breaks when it can.** `back.cppm` gave a
  retained immediate template an unreachable native body only when its IR held `sadd_overflow`
  or `smul_overflow`, the checked operations native code could not lower. On #2597 the checked
  builtins moved to 128-bit arithmetic that lowers everywhere, and
  `unit.linux_immediate_template_link` failed: the now-lowered body called a consteval function
  with no native definition. The real rule was about immediate functions ([expr.const.imm]: their
  bodies never run natively), so the fix keyed it on that.
  - Do: when an operation becomes supported, grep for code that detects it by name
    (`ir::Op::…` in `pipeline/` and `ir/lower.cppm`) and ask what each check stands for.
  - Learned on #2597.

- **A function that leaves by a jump needs its own unwind row and a run deep enough to fail.** A
  tail call tears the frame down before it jumps, so from the epilogue on the unwind table must
  describe the caller's frame. A unit test of the bytes alone passes when the jump keeps the
  frame, and a short chain of calls passes too, since the stack holds it.
  - Do: for any exit other than `ret`, check the frame row at the instruction after the epilogue,
    and run the code natively a million deep with a large frame, so that a frame left behind
    overflows the stack.
  - Learned on #318.

- **An L1 block's nodes are in dataflow order, not text order.** `ir::Builder::finish` sorts
  each block's nodes topologically, so a `const` written after `coro.save` in an L1 test came
  before it. #318's test of the save-window rule ("a value defined after `coro.save` is not used
  after the suspension") then lowered without the expected error, and a lowering bug was hunted
  that did not exist.
  - Do: state a rule about where a node sits in terms of the state it takes. Test it with a node
    that consumes the state, such as a call, not with a pure value.
  - Learned on #318.

- **A POSIX runtime archive can acquire a C++ exception dependency.** The bootstrap compiler
  emitted `__gxx_personality_v0` for calls in the OpenMP team archive's `noexcept` C entry point.
  A ycxx link with `-nostdlib++` exposed the dependency. Build this runtime with
  `-fno-exceptions`. Verify the archive in a native link with `-nostdlib++`. Learned on #2722.

- **OpenMP parallel depth and active depth answer different questions.** A size-one region
  increases the parallel depth. The active-level limit compares against enclosing teams with
  more than one participant. Test both an active team entered from a size-one region and
  nested serialization from an active region. Check the caller's inquiries after each join.
  Learned on #2739.

- **An OpenMP worker inherits controls for its implicit task.** The thread that encounters a
  region also executes a child task, so thread-local settings alone can leak changes back to
  the encountering task. Test a setter on rank zero, a sibling inquiry, and the caller's
  inquiry after the join. Use a list of thread counts to test both inheritance and the request
  for the next nesting level. Learned on #2741.

- **After merging main, grep for the names you added before you spend a build turn.** On #293,
  the review fixes added a `Sema::class_scope_declares` helper. Main had meanwhile added a member
  with the same name and meaning, the merge was clean, and the build failed on the redefinition.
  An earlier turn had already failed on a diagnostic message over the 119-character limit. While
  the build-turn queue and the merge trains were busy, each failed turn cost one to two hours of
  waiting for a 5-minute build.
  - Do: after merging main, run `git grep -n '<name>('` for each function you added, and check
    new `diag.cppm` messages against the `message` length limit. Build with `-- -k 0` so one turn
    reports every error.
  - Learned on #293.

- **A cyclic OpenMP chunk starts beyond the range on some workers.** Keep the candidate start
  and stride wider than the induction variable. Test the start against the trip count before
  narrowing it, and clamp the chunk end before the body. A short loop with an `INT_MAX` chunk
  and several workers exercises the bound without a long-running test. Learned on #2746.

- **A failed comparison can explain the substituted value as well as the expression.** The
  entry thunk's return value identifies the integer comparison and its converted operands
  remain in the interpreter frame. Observe those operands during evaluation and present the
  result on the original constraint. An overloaded operator or an unevaluated constraint
  operand cannot supply those comparison values.
  - Learned on #3614.

- **A capability constraint can report which requested rights a token lacks.** Give the
  missing-bit check a descriptive name, preserving the constrained overload and private issuance.
  Check a partially authorized request and an empty request across portable compilers and YCXX.
  - Learned on #2546.

- **Manifest field errors have distinct evidence even when they share a headline.** Check that
  the selected plan keeps an escaped field's full visible caret and omits a rename suggestion
  when the correctly spelled field is already present. Compare the selected report with JSON.
  - Learned on #3628.
- **A successful trace event can have warning evidence.** Inventory the warning producer and
  transport separately from their error counterparts. A cold frontend can present the warning,
  and a reused build still has to carry it when the frontend does not run.
  - Learned on #3638.

- **A watch request and its child can display the same report through different paths.** The
  request pane combines build diagnostics, tool output, a status line, and watched files.
  - Do: keep diagnostics separate from tool output and apply their colors after wrapping.
    Redraw for a diagnostic or watch list that arrives after the engine has finished.
    Keep the owning child navigable and verify both presentations after a live edit.
  - Learned on #2805.

- **A worksharing `single` selects one thread and synchronizes the whole team.** Emit the
  implicit barrier after the branch rejoins, where every participant reaches it. Use a helper
  called from the team to test that both selection and synchronization use the current team.
  Test bare `nowait` with an executor that exercises progress of a nonexecutor. Learned on #2767.

- **An inclusive OpenMP endpoint needs a wide loop condition.** A valid `int` value at the
  bound may have a one-past position outside `int`. Schedule and compare wide logical
  positions, then add the lower bound and materialize the private index inside the body.
  Exercise an empty interval and a one-element inclusive interval. Learned on #2771.

- **Retire a narrow profile's gate when the general mechanism lands.** The hosted union-constructor
  profile (#738) came with a parse diagnostic for every other potentially throwing union
  constructor. Irgen's general landing pads (#1929, #1932) later covered those constructors, but
  the gate stayed. It blocked libycxx's `optional` and `expected` storage unions in #3714. The
  same irgen code skipped anonymous-union variants with a destructor rule ([class.dtor]/13) that
  does not apply to construction ([except.ctor]/3), which was silent wrong code.
  - Do: when a general mechanism lands, grep for the profile's diagnostics and pipeline fields.
    Delete them, and turn the profile's "unsupported" checks into positive runs.
  - Learned on #203 (slice for #3714).

- **The macOS Clang oracle links the SDK's libc++, older than the release's headers.** On #3742,
  a `std::visit` run test failed only on `macos-arm64 oracles`, at the link, with undefined
  `std::__bad_variant_access_with_msg`. Three pushes then went to guessed link flags, each tested
  in a 10-minute macOS CI round. The release's dylibs (`-L<lib> -rpath`, `-lc++abi`) aborted every
  throw and crashed `std::cout`. Its static archives crashed `std::cout` and, through
  `Compiler.build()`, also reached compile-only steps and broke the module tests.
  - Do: when a symbol is undefined only on the macOS Clang oracle and no macOS host is at hand,
    mark the test `XFAIL: clang@darwin-arm64` with `PARITY: #3752` and add it to #3752. Don't
    iterate on link flags through CI.
  - Learned on #3742.

- **Pin the cross assembler alongside GCC for metadata ingress tests.** AArch64 GCC 16.2
  needs an assembler that accepts the build-attribute directives. GNU Binutils 2.44 stopped
  before object creation, while 2.47.50.20261204 emitted the `.ARM.attributes` witness.
  Keep the original object for the reader check and use `readelf -A` to identify its optional
  feature values. [#3471](https://github.com/yrashk/ycxx/issues/3471)

## Data the front end needs

- **Look up the tag behind a same-name typedef.** In C++,
  `typedef struct Item Item;` redeclares the name of an existing
  class or introduces both declarations together. The typedef can
  be the last declaration found. For `struct Item *`, require a real
  tag with the same name and scope. An anonymous class's linkage name
  and an alias imported from a different scope are insufficient.
  Check a C header from a C++ consumer as well as standalone lookup.
  ([dcl.typedef], [basic.lookup.elab], [dcl.type.elab], #4034)

- **Carry each project's source language into its preprocessing configuration.** Resolve
  the authored override or suffix while planning a source and reuse the setting for
  target, host and inspection requests. The configuration fingerprints the language
  and sends unsupported C inputs to the preprocessing guard.
  [#3416](https://github.com/yrashk/ycxx/issues/3416)

- **Keep the C parameter object type separate from the function signature.**
  Preserve the written qualifiers for the body. Use the shared function type
  constructor to remove top-level parameter qualifiers for compatibility.
  Test a qualified pointer and a pointer to a qualified object separately.
  [#3420](https://github.com/yrashk/ycxx/issues/3420)

- **Keep shift precedence independent of operand sequencing.** C and C++
  shifts bind at the same relative rank and have different sequencing rules.
  Verify neighboring precedence levels and preserve the C++ parser's handling
  of a right angle that ends a template argument.
  [#3969](https://github.com/yrashk/ycxx/issues/3969)

- **Quote source names in line markers and `__FILE__`.** Keep the raw paths for lookup and
  diagnostics. Escape quotes, backslashes and control bytes so each rendered string occupies
  one line. Preserve printable UTF-8 and use three octal digits for control or invalid bytes
  that need a numeric escape. Check a digit after the escape, the root marker and both
  transitions around an include.
  - Learned on #4058 and #4063.

- **Select numeric suffix rules at pp-number conversion.** Share the spelling scan and
  value decoding. Use the source language for suffix selection and preserve the original
  suffix offset for diagnostics. Keep a matched `wb` or `WB` pair signed unless it also
  carries `u` or `U`. Check lexer magnitude limits separately from the directive evaluator's
  signed range. Map a directive diagnostic through the phase-2 source map. For a paste,
  use the operand supplying that byte when its spelling can be verified in the current
  file. Otherwise use the existing invocation location. [#3485](https://github.com/yrashk/ycxx/issues/3485)
  [#3604](https://github.com/yrashk/ycxx/issues/3604) · [#4031](https://github.com/yrashk/ycxx/issues/4031)

- **Map ordinary C numeric diagnostics through phase 2.** A flattened token's
  spelling starts at a physical byte, while its classifier offset is logical.
  Reuse the directive spelling check and the translation unit's splice rule.
  Verify the spelling at the resolved source site before mapping the offset.
  [#4072](https://github.com/yrashk/ycxx/issues/4072)

- **Check object-like macro spacing before normalizing replacement tokens.**
  Use logical token whitespace after phase 2 and comment removal. A splice can
  create adjacency, and a comment can supply the required space. Keep the cached
  diagnostic separate from the driver's warning and strict-error presentation.
  [#3778](https://github.com/yrashk/ycxx/issues/3778)

- **Check C preprocessing commas on the evaluated path.** Parse an unevaluated
  comma in the middle operand of `?:` even in strict C. Keep a peer extension
  warning with the cached branch and apply the warning flags when displaying
  it. Test a header edit that changes reachability and an unchanged request
  with `-pedantic-errors` before and after `-Wno-pedantic`. (#3754)

- **A target's builtin support does not establish frontend support in both source languages.**
  A C23 `__has_builtin(__atomic_load_n)` probe succeeded because the target can lower the operation,
  then the C call failed because only C++ recognized the builtin.
  - Do: check the effective translation-unit language before advertising a builtin. Exercise the same
    authored probe in both languages and switch the resident configuration without editing the source.
  - Learned on #3563.

- **Validate a C conditional attribute probe after expanding its operand.** Expand the operand
  as ordinary preprocessing tokens, then check for a simple or scoped attribute name, excluding
  other reserved probe names. A replacement can supply a delimiter. Keep the closing parenthesis
  as a diagnostic anchor for a missing name, and restore conditional operator handling when that
  delimiter is consumed. Verify recovery after a resident edit and compare both peers' opening
  parenthesis rules (#3573).

- **Test a feature operator separately from its answers.** GCC exposes
  `__has_cpp_attribute` in C and Clang leaves it undefined. Even where the
  operator exists, a C++ attribute implementation alone cannot justify a
  positive C result. Check a guarded query and a bare name in an embed
  prefix when switching language or profile. (#4065)

- **Evaluate a nested C embed probe after finding its limit argument.** Rescan
  the balanced argument with the conditional evaluator and preserve each
  resource lookup. Mutate the inner resource in a resident build with the
  source and outer resource held fixed. [#3532](https://github.com/yrashk/ycxx/issues/3532)

- **Classify C embed parameters after ordinary macro replacement.** In C,
  a parameter spelling can name a macro in an argument, supply the resource
  name, or lead to a parameter label after rescanning. Normalize the four
  standard double-underscore spellings before duplicate checks and require
  scoped spellings for extension parameters such as `offset`. Check both
  `#embed` and `__has_embed`. [#3513](https://github.com/yrashk/ycxx/issues/3513)
  [#3517](https://github.com/yrashk/ycxx/issues/3517)

- **Use the C literal's encoding when destringizing a pragma.** The lexer
  has already recognized the entire prefix. Strip it before the shared
  quote and backslash handling. Verify the pragma's effect through a
  shared-header edit and check the same source under both languages.
  [#3801](https://github.com/yrashk/ycxx/issues/3801)

- **When the draft says "when needed", keep the unsubstituted form with its bindings.** #2170
  substituted a class template member's requires-clause when the class was instantiated, in
  conjunction order, so that a mapping after an unsatisfied conjunct was not instantiated. A CRTP
  base (`view_interface<ref_view<R>>`) still had its atoms checked while the derived class was
  incomplete, which cached `range<ref_view<R>>` as false, and mappings such as `iterator_t<D>`
  still called into the incomplete class. Skipping the check for an incomplete argument then
  failed in the substitution itself (#2178). Keeping the pattern's normal form and the
  specialization's arguments as one value (`ast::VBoundConstraint`, as `VConceptParameter` defers
  a concept-id) needed changes only where a form is consumed: substitution, dependence,
  satisfaction, failure notes and subsumption.
  - Do: for a deferred step ([temp.inst]/17), store what it needs and resolve it in the consumers;
    do not make the eager step more careful.
  - Learned on #2178.
- **Test a new kind of constrained declaration with an atom, not only a concept-id.** A
  deduction-guide declares no entity, and replaying an atomic constraint took the template head
  from the item's first declared entity, so `requires (sizeof(W) == 4)` on a guide never found W,
  while `requires C<W>` passed: a concept-id's atoms live in the concept's own item. Every
  constrained guide in `<ranges>` (`iota_view(W, B)`) failed through this one gap. Probe each
  constrained form with a plain expression, a trait and a concept-id (#3718).

- **A data object the back end defines with a local symbol also needs a direct-access entry.** The
  first #3747 build emitted the descriptor of `typeid(Hidden*)` (an enumeration in an unnamed
  namespace) as a local symbol, and codegen failed with "symbol address needs a direct or
  GOT-relative reference": the per-unit access query (`SymbolAccess`, back.cppm) lists local
  definitions from `functions`, `variables` and `dynamic_tables` only, and gives everything else
  external a GOT entry.
  - Do: when a new kind of definition can bind locally, add it to that query's `direct` list, and
    test it with a type from an unnamed namespace as well as a global one.
  - Learned on #3747.

- **Check C main fallthrough against the effective hosted mode.** A freestanding
  startup path can use the same symbol. Exercise an unchanged C main across both
  modes, and verify that the hosted compound keeps its written statements when
  shared lowering supplies the return value. [#3556](https://github.com/yrashk/ycxx/issues/3556)

- **Identical tokens can need different semantic reuse keys.** The C23 design review (#3415)
  used `sizeof('a')` as a control. C and C++ can see the same tokens and make no different
  lookups, yet compute different sizes. Include the effective standard in contextual selection
  and test both orders with the same resident session. Apply the same check when a fixed
  embedding TU changes languages and preprocessing cuts off early.

- **Check type identity and transport separately for extended floating types.** Binary32 and
  binary64 use the same numeric formats as `float` and `double`. A test of only the result value
  can miss a type aliasing error that changes overloads and symbols. Check type identity and
  arithmetic rank in a constant expression. Check native rounding with a runtime operand near
  the loss-of-precision boundary, passed through an ordinary function. GCC can keep extra
  precision in a binary16 literal comparison, so assign it to the named type first. Exercise a
  libc include before `<stdfloat>` to cover glibc's fallback typedefs for the GNU compatibility
  version. Learned on #2302.

- **When a gate of many conditions refuses, find out which one before relaxing any.** The
  constant evaluator's "does not evaluate 'alloc'" for a class with private members (#2530)
  looked like the `!user_ctors` clause of `constant_record_layout`. Relaxing it changed nothing,
  and a rebuild cycle was lost. A one-line debug print showed the refusal came from the field
  loop: `Sema::is_aggregate` ignores access, so the class counted as an aggregate, and aggregates
  with non-public fields were refused.
  - Do: print the failing condition (`YCXX_NO_DAEMON=1` so the print reaches the terminal) before
    editing a compound gate. (`is_aggregate` looks at access since #2531.)
  - Learned on #2530.

- **An AST node's payload is at most 32 bytes: say "absent" with a none child, not a flag.** On
  #293, `DeleteObject` needed to know whether the class's `operator delete` takes the size. A
  new `bool sized` pushed the node past the limit, and `nodes.cppm`'s static assertion stopped the
  build after a full rebuild of everything that imports it. The size child set to `Child{}` when
  no size is passed carries the same fact for free. In `NewObject`, the new flag fit only next to
  the other flags, before the `EntityId`.
  - Do: before adding a field to a node in `src/ast/nodes.cppm`, add up its payload (an
    `ExprInfo` and a `Child` are 8 bytes each, a handle 4). Encode an optional operand as a none
    child, and keep `bool` fields together.
  - Learned on #293.
  - On #2149 both nodes were full at 32 bytes, and two rebuilds hit the assertion again. A
    `ChildList` (8 bytes, like a `Child`) replaced `DeleteObject`'s size child and holds the size
    and the alignment. A `u8` enum of the release's form (`ast::UsualRelease`) replaced
    `NewObject`'s `deallocation_sized`. Before editing a file, grep this file for its name.

- **Print a program's exit status before anything else in the line.** On #2149 a hand loop over
  the oracles printed `echo "$(basename $f) exit=$?"`. The command substitutions run first, so
  `$?` was `basename`'s 0. A test that both oracles fail looked as if it passed, and CI's oracle
  job found it.
  - Do: check new tests with `tools/test --cxx gcc <paths>` and `--cxx clang <paths>`, which run
    them exactly as CI's oracle job does. In a hand loop, save the status first (`./t; s=$?`).

- **A fact that bails out on a case may be computed before the data for that case exists.**
  `class_trivial_copyability` gave up on constrained special members, so `std::pair`'s trivial
  copyability was "not supported yet". That blocked `<chrono>` and `<regex>` matching. The
  eligibility it needed was already computed, by `eligible_special_members`. But the class
  completion code called it after recording the facts. Swapping the two calls was half the fix.
  Twelve oracle probes then found the one place where GCC 16 and Clang 23 differ: a kind none of
  whose declarations is satisfied. That difference became a `-fcompat=clang` row before any
  test depended on it.
  - Do: when a computed fact refuses a case, grep for a pass that already computes what it needs,
    and check the call order at each completion site. Before choosing the rule, probe both
    oracles on the edge cases: all declarations unsatisfied, a deleted declaration that is more
    constrained, and the declaration reached through a subobject.
  - Learned on #2077.

- **Reduce a header regression from a copy of the header, and require the one error alone.**
  `<expected>`'s "IR is ill-formed" (#2564) did not reproduce in hand-written look-alikes of
  `__swap_value_with_error` (union members, `construct_at`, try/catch, the lambda). A line delta
  over a local copy of `core/expected.hpp` (`-fsyntax-only`, keep a removal only while the
  ill-formed error is the only error) plus a few manual cuts got to seven lines: `if constexpr
  (true)` in a member of a class template with a parameter `X& rhs`. That pointed straight at
  #2140's import of every class reference parameter, which needed no build-by-build bisect.
  - Do: delta-reduce from the real header in the scratchpad, with an oracle that rejects any other
    error, before guessing at the shape.
  - Learned on #2564.

- **Look for an unused form before adding one.** #2511 needed IR paths to tell a class's direct
  nonvirtual `A` from its virtual `A`. The issue suggested indexing bases by position through the
  AST, the layout query and the interpreter. But `ir::Step::vbase` already existed, declared and
  never produced. Giving it the meaning "the virtual base of this class" changed one lookup and
  two irgen sites. Every other producer of `Step::base` kept its meaning.
  - Do: before designing a new IR or AST form, grep the existing enums for a declared but unused
    value that fits, and check that nothing consumes it yet.
  - Learned on #2511.

- **Test a pack feature with zero, one and several elements: one element can hide a nested
  pack.** `format_string<Args...>` (an alias over `type_identity_t<Args>...`) nested the function's
  pack inside the alias's, so the class always had one pack element (#2518). Calls with one
  argument passed, which made the zero-argument failure look like an empty-pack special case
  and the two-argument failure look like a library bug in `std::format`'s argument count.
  - Do: probe `sizeof...` of the resulting class for 0, 1 and 3 elements before reading the
    failure as a special case.
  - Learned on #2518.

- **A pack expansion's pattern can depend on its pack while no subexpression's value does.**
  `<mdspan>`'s `extents<I, ((void)Ip, dynamic_extent)...>` names `Ip` only under a cast to `void`,
  so neither the cast nor the comma was value-dependent, and the parser recorded no form for
  either. A five-line probe that varied one operand at a time (`(Ip, 1)` passed, `((void)Ip, 1)`
  and `(Ip, -1)` failed) separated the three causes before any code was read.
  - Do: record an operator's dependent form whenever one of its operands has a form, not only
    when its own value is dependent, and probe each operand shape of a failing argument alone.
  - Learned on #209.

- **An array's cv-qualifiers live on its elements, so reading them off the array finds none.**
  `rc<const T>` did not match `const char[2]` (#2513): deduction compared the cv of A's own type,
  and `Interner::qualified` had put the `const` on the `char` elements ([basic.type.qualifier]/3).
  `std::remove_const_t` kept the `const`, `std::formattable` failed, and the error surfaced as a
  static assertion in `make_format_args`, far from the cause.
  - Do: when comparing or stripping cv on a type that can be an array, go through its innermost
    element (`element_cv`, `remove_element_cv` in `src/sema/templates.cppm`).
  - Do: when a library alias such as `format_string<Args...>` fails to deduce, write the alias
    out by hand and try its parts alone. The bare `typename ti<A>::type` deduced fine; only the
    form nested in a template-id did (#2509).
  - Learned on #2509 and #2513.

- **A member that a specialization synthesizes has no pattern expression to mark its calls
  dependent.** `Pair<Throwing>`'s defaulted `==` came out deleted when `Throwing` and its
  `operator==` were declared after the template. The trial `Sema` that completes it had the
  point of instantiation, but argument-dependent lookup used it only for calls that the pattern's
  analysis recorded as dependent, and a synthesized comparison has none, so lookup ran at the
  template's own position. A gdb breakpoint on `Sema::diag` (with `YCXX_NO_DAEMON=1`) named the
  `invalid_operands` diagnostic in a few minutes.
  - Do: when a specialization synthesizes a member (a defaulted comparison, an implicit special
    member), treat every call in it as dependent (`AtItem::instantiation_calls_all`), and test an
    operand type declared after the template, with a hidden friend and with a namespace function.
  - Learned on #295.

- **An expression can fail because the declarations it calls were never admitted.** On #293,
  `new (a, 'm') int` reported "no matching function for call to 'operator new'" after the
  parser, sema and lowering for several placement arguments were done. Item analysis admitted a
  written global allocation function only in the usual, tagged or reserved shape. It rejected
  `operator new(size_t, Arena&, char)` at its declaration, and the run test showed only the later
  overload failure. In the same way, a new-initializer that called a `noexcept` function counted as
  potentially throwing.
  - Do: before extending a call-like expression, probe an explicit call of the functions it will
    call, such as `::operator new(4, a, 'c')`. A rejected declaration then shows its own
    diagnostic. Also probe the initializer forms the lowering's proofs accept.
  - Learned on #293.

- **A spelling that only one construct can have can be rewritten when the parser's tokens are
  made.** `kw_noexcept` is checked at about 30 sites: the item splitter, the declarator suffix
  lookaheads, deferred member exception specifications and replay. On #2117, `throw ( )` could
  only be the empty exception specification, since no expression is `()`. One rewrite in
  `pp/tu.cppm` to a `noexcept` token covered every site, with no new parser state.
  - Do: before adding a token kind or a parser branch for a legacy or GNU spelling, check whether
    its exact token sequence is unambiguous. If it is, map it to the standard token at
    materialization, as the lexer maps `__inline` to `inline`.
  - Learned on #2117.

- **`ClassRec::fields` holds unnamed bit-fields too.** A `: 5` or `: 0` is a `FieldRec` with an
  empty name, and so is an anonymous struct or union member, which has class type. Neither is a
  member ([class.bit]), but code that walks `fields` for value bits counts the bit-field's bits
  unless it checks. `__has_unique_object_representations` and `__builtin_clear_padding` both did
  at first (#328); the bug was caught only by reading where defaulted comparison skips them.
  - Do: skip a field whose name is empty and whose type is not a class (`unnamed_bit_field` in
    `Sema`) wherever fields stand for members or value bits.
  - Learned on #328.

- **A construct in a template pattern needs only a well-formed dependent node.** `<unordered_map>`
  stopped at `auto [__f, __l] = __range_of(k);` in a member of a class template. Function
  templates are parsed again from their tokens for each instantiation, so binding "at
  instantiation" needed no deferred state.
  - Do: when a construct fails in a pattern because its operand is dependent, give the names it
    declares `Builtin::dependent` and return a node that holds the operand. Do the real work on
    the instantiation's parse, which sees concrete types (`bind_structured`).
  - Do: a call that only argument-dependent lookup may find, with explicit template arguments
    (`get<i>(e)` in [dcl.struct.bind]/4), is a `DepName` callee with `explicit_template_args`.
    `with_adl` carries the arguments to the overload set it builds.
  - Learned on #285.

- **Add a builtin family from libycxx's carrier, not one spelling per issue.** `__builtin_acosf`
  (#1615), `__builtin_acos` (#1634) and `__builtin_acosl` (#1625) were three issues and three
  slices. Each fixed only the first error of `<cmath>`, the next spelling in the same `if
  constexpr` carrier. On #1625 one generated table covered 165 `<math.h>` builtins, so the
  header's builtin errors fell from about 130 to none. #2003 already tracked the
  classification builtins, but it turned up only after they were written.
  - Do: grep the header for every `__builtin_` name the string tables lack. Search the open
    issues for each family before you start, and take them in one slice when they share a
    lowering.
  - Learned on #1625.

- **A declaration that shares its template's name must stay out of name lookup.** On #1594 the
  first in-class partial specialization of a member variable template worked. The second was
  registered under the first, because "the earlier member named `v`" was that partial
  specialization and not the primary template. In the same way, `key<A, B>` reported arguments
  that did not match `key`.
  - Do: when a new declaration kind reuses a name (partial or explicit specializations,
    deduction guides), skip it in `members_before` and in the class's member records. Test with
    two or more such declarations, not one.
  - Do: rerun the header sweep on current `main` before starting from a reported first error. The
    brief for `<unordered_map>` named `hash_table.hpp:557`, but the first error on `main` was at
    line 596.
  - Learned on #1594.

- **A declaration's identity is only complete after `associated_constraints()`.** Its
  `constraints_fp_` holds the requires-clauses' tokens from the start, but the head's and the
  invented parameters' type-constraints are mixed in only by `associated_constraints()`. The
  in-class redeclaration check and the out-of-class definition's match ran before it, so
  `template <class T> int f(T);` and `template <Small T> int f(T);` were "redeclarations", and a
  class template's `int f(Small auto)` defined outside it matched no member (#286).
  - Do: compare a member template's identity with `associated_constraints_fp()`, which gives the
    final fingerprint whether or not `associated_constraints()` has run.
  - Learned on #286.

- **Measure a header matrix, not one program, once the program works.** By the time #776 was
  re-measured, `<iostream>` hello had 0 errors on Linux. The useful measure was each standard
  header alone: 45 of 115 still failed. Ranking their first errors showed a few roots blocking
  several headers each, and #2109, a one-predicate gate, unblocked `<bitset>` and moved three
  more headers past it. The gate was an allowlist written for the first case it met (#1277).
  - Do: when a goal program passes, switch to the per-header matrix (#776's method) and rank roots
    by the headers they block first.
  - Learned on #2109.

- **Check whether a form the type already holds just isn't recorded yet.** #1191 sat for a week
  after its member slice, described as needing "a `VDepOp`-style value in the type". Array types
  already held any `VDep*` bound, and template arguments already recorded operators and layout
  queries in that form. Turning the recording on for a declarator's bound took a few lines, plus
  substitution, deduction and mangling for the general case. The alias forms had also become a
  parser crash (`pattern_packs_.back()` on an empty stack) that nobody had re-measured.
  - Do: re-run an open issue's repro on current main before planning. Then look for an existing
    representation the new context can feed before designing a new one.
  - Learned on #1191.

- **An allowlist of contexts for a general rule leaves the rest broken.** `incomplete_class_member`
  let an unevaluated operand name a data member without an object only in a nested enumeration
  or a class assertion, the two contexts its first issues needed. `sizeof(v)` in a static data
  member's initializer, a member's leading `decltype(a)` and an array bound kept failing with
  "needs an object" for months (#1299, #1191).
  - Do: when a rule is general ([expr.prim.id.general]/4: any unevaluated operand), state its
    condition as the rule does, and carve out only the exceptions the draft names.
  - Learned on #1299.

- **irgen emits both arms of `if consteval`, so a run-time-only refusal belongs in lowering.**
  The design check for #2050 put the refusal of a class exception object built in place in irgen.
  irgen emits the constant-evaluation arm too (`consteval_br`), and only lowering drops it. An
  irgen refusal would have failed every run-time function whose `if consteval` arm throws, as
  libycxx's `__raise_std` does.
  - Do: refuse a construct that only run-time code cannot handle where lowering meets it on a
    reachable edge, and test it with a run test that has it only in an `if consteval` arm
    (`tests/own/throw-expression/consteval-arm-class.run.cpp`).
  - Do: when a check depends on an oracle's reading of "possibly parenthesized", probe the
    parenthesized form separately: GCC 16 moves `return (x);` but not `throw (x);`.
  - Learned on #2050.

- **A lambda whose type the definition cannot finish is type-dependent.** In a function template,
  `void (*f)(int) = [](int) {};` was rejected in the definition, not the instantiation. The
  definition leaves an undeduced `void` result to its instantiations (`close_lambda` skips
  deduction `in_pattern()`), so the pattern's closure has no invoker, yet the lambda-expression
  was not marked dependent, and the conversion ran and failed there (#2383).
  - Do: when a definition defers part of an entity's type to its instantiations, mark the
    expressions of that type dependent, so the checks that need the type wait too.
  - Do: probe a template-only failure with the template never instantiated. If it still fails,
    the definition is checking something it should defer.
  - Learned on #2383.

- **A stand-in keyed on a broad property outlives its reason.** #569 kept every lambda that
  returns a polymorphic class out of native code, because such classes had no native layout then.
  #309 later gave most of them one, but the flag still keyed on `polymorphic`, so libycxx's
  error factories stayed without code until #2360.
  - Do: key a stand-in on the exact fact it waits for (here `virtual_layout_unsupported`, which
    `require_supported_virtual_layout` reads), so that it lifts by itself when that fact changes.
  - Learned on #2360.

- **Reduce the header's own path before naming the wall behind a refusal.** #2050 traced
  libycxx's `error.hpp:89` failure ("the function type is unavailable") to the throw lowering, and
  planned class exception objects to remove it. With them done, the same error remained: the
  throw's operand calls a lambda that returns a polymorphic class, and closures with such a
  result have no native code (#569's stand-in, now #2360).
  - Do: reduce the failing header line to a few lines without the suspected feature (here, the
    lambda call without `throw`) before planning, and check that the reduction fails for the
    reason the plan removes.
  - Do: `finish_unit` no longer has the class records. Note the class facts a later step needs
    in `UnitPart` while `unit_of` has them, as `described_exception_classes` does.
  - Learned on #2050.

- **A member's declarator is read while its class is incomplete.** On #2181, giving a member
  function's trailing return type `this` was not enough: `this->base` failed with "'B' is an
  incomplete type" and `base` with "needs an object". Class member access needs a complete class,
  and an unqualified member name goes through `Sema::incomplete_class_member`, which finds only
  the members declared so far (`earlier_member`) and had no object to name them through.
  - Do: for anything in a member declaration that refers to the class's members (trailing return
    types, default arguments, noexcept-specifiers, requires-clauses), test it in the class's own
    member-specification, not only in an out-of-class definition, where the class is complete.
  - Do: when a symbol fails with "a type the front end left dependent", find which operand of the
    written `decltype` has no written form (`Parser::written_atom`).
  - Learned on #2181.

- **A quick special-member check that cannot decide must fall back to overload resolution.**
  `declare_copy_assignment` read each subobject's own record. A member whose class had an
  explicitly defaulted, or a second, `operator=` was "not sole", so the class got `memberwise` or
  `unsupported` without asking which operator is selected. `HoldsDefaulted { Defaulted d; }` was
  then not trivially assignable, and a requires-expression read "unsupported" as "not satisfied"
  (#360, #1303).
  - Do: let the quick checks decide only what they can prove (trivial, a const or reference
    member), and classify the rest with `classify_special_member`, as defaulted operators are.
  - Do: before you add a second implicit member (such as the implicit move), grep for
    `implicit_copy_assignment()` and `count(…, "operator=")` callers that assume one operator.
  - Learned on #360.

- **A stand-in that runs a different operation is a miscompile, not a limit.** Until #244, ycxx
  had no implicit move constructor for most classes, and the implicit copy stood in for it.
  A guard (`stands_for_move`) refused only when a defaulted operation was involved. With
  user-provided moves, `struct L : D {}` silently copied its `D`. Six probes (member, base,
  array, class template, nested and local class) ran the copy constructor. The defaulted path
  already defined such a move (`copy_constructor_root` with `move`), so the fix was declaring
  the member.
  - Do: when an operation is approximated by another, probe the cases the guard does not
    cover with GCC and Clang as oracles before relying on it. Prefer refusing everything the
    stand-in cannot prove equivalent.
  - Do: give an implicitly declared function its exception specification in its type
    ([except.spec]/8). `Program::defaulted_nonthrowing` answers `noexcept(…)`, but the ownership
    policy checker and other pipeline code read `fn_noexcept` from the type. The first #2368 head
    failed `unit.policies_contracts` because of it.
  - Learned on #244.

- **Two "depth-first" orders of virtual bases differ.** Itanium's inheritance graph order, which
  lays out the virtual bases and orders the vbase offsets, visits a virtual base before its own
  bases. [class.base.init]/13 constructs a virtual base only after the virtual bases it has, as
  GCC and Clang do: in `D : B, C` with `B : virtual V` and `V : virtual A`, `A` before `V`.
  #2409 used the layout order for both, which only direct virtual bases without virtual bases of
  their own could not show.
  - Do: keep the two orders apart (`VirtualBaseLayout::virtual_bases` and
    `construction_order`), and test a virtual base that has a virtual base of its own.
  - Learned on #1780.

- **A subobject step that finds nothing is offset zero, silently.** `QueryLayout::step` found a
  base step's subobject among the class's direct bases only, and returned an empty `SubObject`
  for anything else. When #1780 let a diamond's complete-object constructor initialize its
  indirect virtual base, the initializer wrote `A::a` at offset 0, where the vptr goes, and left
  the real `A::a` zero. Nothing diagnosed it; the program only returned the wrong value.
  - Do: when a step reaches a new kind of subobject, check that `step` knows it, and test a
    value read back through another path (a reference to the base), not only that it links.
  - Learned on #1780.

- **A new entity kind is distinct only by what its identity mixes in.** #2409 gave each
  constructor of a class with virtual bases a base-object entry (C2), made with
  `destructor_variant`: kind, name, type and scope. `Entities::identity` mixes in the type
  only for some kinds, so every constructor of a class got the same C2 entity: one `_ZN1BC2Ev`
  and no `_ZN1BC2Ei`. A peer calling `B(int)`'s C2 failed to link.
  - Do: when you add an `EntityKind`, check which fields `identity` mixes in for it, and test
    two entities of the kind that differ only in the field you rely on (two constructors).
  - Learned on #1780.

- **A base-object inheriting constructor can have fewer ABI parameters than its name encodes.**
  When the inherited constructor initializes a virtual subobject, preserve the original parameter
  types in the `CI2` symbol. Emit the entry with `this` and its VTT. Verify the change with a
  complete-object call that evaluates a side effect and a written base initializer that leaves
  the virtual subobject to its most derived class. Learned on #2690.

- **A displaced virtual primary can leave an empty slot in a complete table.** Its slot
  still occupies a pointer-sized word, even without a target entity. Use the same slot
  emission for complete and construction tables so a missing target writes zero without
  a relocation. Check both paths with an automatic diamond object whose shared root has
  a virtual destructor. Learned on #2492.

- **Code behind a refusal is untested, however old.** Sema had built the constructor bodies of
  classes with virtual bases since #1796, but the back end refused to emit them. When #1780
  lifted the refusal, `struct B : X, virtual A` constructed `X` before `A` and destroyed `A`
  before `X`; [class.base.init]/13 and [class.dtor]/13 want the virtual bases first and last.
  - Do: when you lift a refusal, read the code it kept unreachable as new code. Run probes that
    log construction and destruction order against GCC and Clang before you trust it.
  - Learned on #1780.

- **`instantiating()` is true inside a member template of a class specialization.** On #1893,
  `Box<int>::g<int>` with a trailing `decltype(h(a))` failed in the mangler with "a parameter of
  an unsupported fundamental type": the parser kept the written `decltype` only when
  `!s_->instantiating()`, so in the instantiated class the member template's own head, still
  unbound, got the `dependent` builtin as its return type. Member templates of plain classes
  worked, which hid it.
  - Do: to ask "is this still a template definition?", use `Sema::in_template_definition()`
    (some parameter in scope is unbound), not `!instantiating()` (no parameter is bound).
  - Do: test a member template of a class template whenever a change touches member templates.
  - Learned on #1893.

- **A constant-evaluation reason can lose the location that explains it.** The interpreter
  reports the innermost failing function and IR node. Use that callee's debug table while
  constructing the related note. Item ID zero can name the first written declaration, so
  test a failing callee in the first item. The expression that required evaluation remains
  the primary location. Learned on #2204.

- **A gate without a reason outlives its purpose.** On #2186, `std::map`'s `rbegin() != rend()`
  failed: `reverse_iterator`'s `operator!=` requires `__x != y` of `__rb_iter`, whose only
  comparison is a hidden friend. `Sema::overloaded` added the instantiation's ADL candidates for
  a binary operator only on non-template classes (`ordinary_classes`), a restriction from the
  first version of that lookup (793572937) with no comment or test. Removing it broke nothing.
  The reduction took longest: the failure needed a class template, an operator rather than a
  call, and no other use of the operator.
  - Do: when a reduction passes in one shape and fails in a near one, vary one axis at a time
    (template or not, operator or call, namespace or not) before reading code.
  - Learned on #2186.

- **A cached macro error still needs the current definition's position.** When a phase-4
  diagnostic points to a macro definition, record its normal region binding and resolve that
  binding while flattening. Test a call in one header with the definition in another, then move
  the definition without changing its expansion. Learned on #2207.

- **Substituting a normal form is not checking it.** On #2156, `std::pair`'s constructor
  overloads failed with "'tuple_size' is an incomplete type" at `tuple_like.hpp:36`.
  `Templates::substitute_constraint` substituted every atom's mapping before satisfaction was
  checked. For `__tuple_like<_Src> && … && __elems_constructible<_TT, __get_types_t<_Src>>` it
  instantiated `tuple_size_v<_Src>` for a `_Src` that the first operand had already ruled out.
  A backtrace from the `incomplete_type` diagnostic (`gdb`, see Toolchain) showed
  `construct` → `substitute_constraint` → `substitute_variable_value`.
  - Do: where a substituted normal form is only checked for satisfaction, use
    `substitute_for_satisfaction`, which stops at the operand that decides
    ([temp.constr.op]/2,3). Keep `substitute_constraint` where the form is compared
    (subsumption, redeclarations). Class template members still substitute eagerly (#2170).
  - Learned on #2156.
  - Do: when a stored normal form must stay comparable, shorten it only where nothing compares
    it. On #2170 a member's clause stops at an unsatisfied conjunct (the member is not viable),
    but not at a satisfied disjunct, whose whole form subsumption still reads. Checking the
    clause only when the member is used is #2178.
  - Learned on #2170.


- **A dependent `sizeof(T)` in a declaration's argument had a form but no value.** On #2156,
  libycxx's `Aligned<T, alignof(T)>` (`core/ptrtag.hpp`) failed with "'template' is not supported
  yet", and once the parser kept its `VDepOp`, the concept was silently false: substitution
  returned no value for a concrete operand, because only token replay (aliases, class bases,
  variable templates) evaluated layout queries. Recorded `VDep*` forms also carry the `dependent`
  builtin type, so `alignof(T) + 1` failed again as an operator's operand.
  - Do: when a `VDep*` form reaches a new context, check both directions: the parser records it
    (`dependent_values_`), and `Templates::substitute_value` evaluates it for concrete arguments
    with the right type. A wrong value there says nothing; only a test with both outcomes
    (`static_assert(P<int>)` and `static_assert(!P<char>)`) shows it.
  - Learned on #2156.

- **A rejected member candidate can have a declaration outside the ordinary declaration index.**
  Use `Program::member_decl` when placing its note, and verify the written declaration in a
  separate header through the editor path. Explicit-object member candidates include the
  receiver when ranked, so their argument numbers in the report must count only the written
  arguments. Learned on #2200.

- **Two `Templates` objects, two sets of hooks.** On #2163, once the alias mangled, the body of
  `template <class V> V from(Rep<V> r) { return r; }` failed in irgen with "Dependent". The
  call's deduction used `Sema::templates()`, which evaluates static members, operators and
  layout queries; `Program::instance` built the specialization's parameters with
  `Program::templates()`, which had none of those hooks, and `substitute(...).value_or(p.type)`
  kept the template's dependent type without a word. `R<V::n>*` failed the same way.
  - Do: when a substitution result falls back to its input, check which hooks the `Templates`
    has. A breakpoint on `Sema::dependent_node` in `gdb` showed the dependent operand in the
    instantiated body.
  - Learned on #2163.

- **A union's special members are decided in three places that must agree.** On #2146, lifting
  the variant-member gate let `special_members` (`src/parse/parse.cppm`) synthesize a memberwise
  copy constructor for a union. `class_trivial_copyability` (`src/parse/special_member_facts.cpp`)
  already called that copy deleted, and `declare_copy_assignment` called the assignment
  unsupported.
  - Do: when you change which variant members a union accepts, check the implicit copy and move
    in `special_members`, the assignment in `declare_copy_assignment` and the facts in
    `class_trivial_copyability`. Also check `classify_special_member`'s union branch, which
    handles defaulted ones.
  - Learned on #2146.

- **Check union construction separately from variant construction.** For a default-initialized
  named union without a variant initializer, spec mode can leave a variant with a deleted
  constructor inactive. Test that an ordinary class still rejects its non-variant member and
  that the older GCC and Clang rules survive in both cold and resident requests.
  - Learned on #2285.

- **"The interpreter does not evaluate 'alloc'" can mean the record has no constant layout.** On
  #2135, a constexpr function that only declared a local of a class holding an anonymous union
  failed with this message. Nothing allocated: `constant_record_layout` (`src/sema/eval.cppm`)
  refuses a record whose `destructor_usable` is false, and the anonymous union's deleted
  destructor made it refuse the enclosing class.
  - Do: when that message names a plain local, check what `constant_record_layout` says about its
    class and each subobject's class before looking at allocation.
  - Do: implicit default constructors are deleted (`ClassRec::default_deleted`) only where a rule
    sets the flag; there is no general derivation. Before you rely on `S s;` being rejected,
    probe a named union and a class holding one: on #2135 both were accepted.
  - Learned on #2135.

- **Check a class-template name against its own parameters.** The forward declaration and
  definition take class-specific paths past the function and variable template checks.
  Use the declaration-scope lookup from [temp.local]/6 on the class-head before registering
  the entity, so type, value and template template parameters get the same diagnostic.
  - Learned on #2397.

- **What an atomic constraint needs from the template arguments can wait.** On #2106, a
  one-element `std::tuple` lost a member because its requires-clause's `_Types...[1]` was
  diagnosed when the class was instantiated. The parser reads every atomic constraint under
  `Sema::ConstraintAtomScope` and reads it again with the parameter mapping when satisfaction is
  checked, where a failed substitution means "not satisfied" ([temp.constr.atomic]/3).
  - Do: when a check inside a constraint would be a hard error only because the arguments are
    already bound, test `in_constraint_atom_` and return a dependent form that fails on
    substitution (as `pack_index_type` does), instead of a diagnostic.
  - Learned on #2106.

- **A class's destructor facts are already in `trivial_copyability.destructor`.** For #218's
  destructibility traits, `destructor_usable` looked like the answer, but it is false for a
  user-provided destructor whose subobject's destructor is deleted (GCC and Clang call that class
  destructible) and true for a union whose implicit destructor a variant member deletes. The
  special-member facts already say ineligible (deleted, or defined as deleted), trivial or
  nontrivial; only the class's own access and the `unknown` cases (constrained prospective
  destructors, unions with nontrivial variants) need more. A trait that is "not supported" for a
  class whose member declarations were lost to an error also hid the real first error (#297).
  - Do: start a class trait from `TrivialCopyability`, check the class's own access from an
    unrelated context, and fail without a second diagnostic when `member_declarations_valid` is
    false.
  - Learned on #218.

- **Closure records skip the class-completion path.** `publish_class` builds a closure's record
  without `record_trivial_copyability`, and leaves `member_declarations_valid` false, so every
  class trait that starts from `TrivialCopyability` said "not supported yet" for a lambda, and a
  closure captured by another closure was unknown too. That stopped `<functional>` on #3714.
  - Do: when a trait or fact is "not supported" for `(lambda)`, check `publish_class` and the
    `!record->closure` exceptions to `member_declarations_valid` before the trait itself.
  - Learned on #218.

- **A property every definition has needs one decision, not an opt-in per kind.** Vague
  linkage was granted case by case over a dozen slices (scalar members, in-class functions,
  destructors, constructors, class-template members), each with its own gate. Every kind left
  out, such as closures, statics, function templates, variable templates or class-type
  constants, stayed a strong symbol. So two units that included `<string>` could not link
  (#1928, #2051).
  - Do: decide such a property once per unit from the definition's origin (`front`'s
    `vague_linkage`), and let collection sites only record that origin (`FunctionDef::vague`).
  - Do: when more output takes a form that some consumer used to reject (here COMDAT groups,
    which archive production and archive links refused), grep for that rejection and run those
    consumers' tests (`ctest -L daemon`, `-L project`) before pushing. The local gate had
    stopped at its unit stage, and CI found both refusals on #2089.
  - Learned on #1928 and #2051.

- **Check the deduced class type and the constructor separately.** In the draft's overload
  example, the nested deduction guide selects `A<A<int>>`, and the selected constructor then
  accepts an `A<int>`. Assert the type and give each constructor a distinct runtime result so
  the test checks both choices.
  - Learned on #2385.

- **A constructor needs a valid class to test a constant expression.** A rejected specifier
  on the class can erase the type and leave lookup errors at its constructor and initializer.
  Use a valid class for the constructor checks and a standalone declaration for the specifier.
  Verify the initialized members in a translation unit that compiles successfully.
  - Learned on #2341.

- **An error in a header that nothing instantiates comes from the pattern's own analysis.**
  `<vector>` alone failed at `if constexpr (__y_bitwise())` with "the called function's body
  cannot be evaluated yet". The `consteval` and `if !consteval` on that line were not the cause:
  the unqualified call of a static member of the current instantiation was taken as
  non-dependent, so the definition evaluated the pattern's member. `V::f()` was dependent already,
  and `f(1)` for a member `void f(T)` failed overload resolution in the same way.
  - Do: reduce such a failure to a class template with no instantiation, then compare the
    qualified and unqualified spellings, static and non-static members, and members with and
    without a dependent type. Check each lookup path into the current instantiation
    ([temp.dep.expr]/3, [temp.dep.constexpr]/2), not only the one in the report.
  - Learned on #468.

- **Exercise each condition that can discard a generic lambda's branch.** For the draft's
  `B && sizeof(a) > 4`, use a wide argument with `B` true to observe the captured value. Then
  check a wide argument with `B` false and a narrow argument with `B` true, so each condition
  independently discards the branch.
  - Learned on #2375.

- **Substitution does not change a dependent expression into a declaration.** When replay
  resolves a type in `T::x * i;`, the written statement still parses as multiplication.
  Put the statement in its own block when testing this rejection. A mistaken declaration
  could otherwise fail by redeclaring the parameter and hide the parser bug.
  - Learned on #2338.

- **A target picked by a bool sends every new target to the other branch.** The policy body
  queries chose their semantic world with `linux_target ? x86_64_linux : aarch64_darwin`. On
  #1991, AArch64 Linux bodies were read in the Darwin world: effect checks aborted on a missing
  entity and ownership checks gave a wrong finding, so slice 2 refused `-fcheck-policies`.
  - Do: key a target-dependent query by `obj::target` and map it with `source_target`, or pass
    the `ast::Target`. When adding a target, grep for `x86_64_linux :` and `? ast::` ternaries.

- **A replay skips what the template's analysis measured; it does not re-scan tokens.** On #340,
  a class template specialization skipped a static data member template's initializer by
  balancing `()[]{}` up to `;` or `,`, so `P<N, 1>::value` ended at the comma (a review P0). The
  splitter cannot tell `<` from less-than either.
  - Do: record the extent in the pattern's analysis (`Program::set_static_initializer`) and
    `seek` to it in the replay, as lazy static members do.
- **An import keyed to "the receiver" sees only the top-level call.** On #2140, a class reference
  parameter became an unknown object only when it was the receiver of the whole expression
  (`direct_local_receiver`), so `r.f()` imported it and `!r.f()` failed with "cannot be evaluated
  yet". A probe matrix with one wrapped form per case found it at once.
  - Do: when a rule holds for every use of a name ([expr.const] for unknown references), import
    the name, not the one position a fast path recognizes, and test the form inside an operator.
  - On #2151, walk the expression to find named automatic receivers of ordinary member calls.
    Verify calls under an operator and in an argument, including a value read that must fail.
- **A parser mode that every template-id resets cannot describe what encloses the argument.**
  On #2133, `template_argument_list` resets `template_argument_replay_` to `none`, so a template
  argument could not tell that it sat in an initializer each specialization reads again, and a
  member call such as `bc<!value<T>.f()>` was refused in a variable template's initializer.
  - Do: keep a fact about the enclosing context, such as `replayed_initializer_`, in its own flag
    that nested template-ids and type-ids keep. Check where each existing mode is reset before
    reusing it for a new question.
- **Small semantic groups can repeat large headers.** On #978, the seven main-file groups of one
  standard-library fixture each analysed thousands of the same header items. The largest
  costs were in semantic analysis and the END worklist, and collecting the dependency trace
  took under a tenth of a second per group in the isolated profile.
  - Compare CPU time as well as wall time, and time item analysis, END and tracing
    separately. Test the largest header fixtures together, as the Linux test driver does.
    A small source run can share the specialization work in one group and run concurrently
    with the headers.

- **A point is not an item.** `Program::is_complete(c, item)` and its kin also get points past
  the item table (`end()`, an instantiation point). On #117 a helper that walked `items[k].parent`
  from such a point read past the table, and the `<iostream>` run segfaulted with no diagnostic
  (exit 139, an empty log that first read as "0 errors"). Bound-check any per-item helper a point
  can reach, and check a compiler run's exit status before its error count.
- **Items inside bodies need their owner in their identity.** Local classes (#117) are items whose
  scope paths name no function, so same-shaped classes of two functions got one id: `instance()`
  threw, diagnostics landed in the other function, and group reuse switched off. The review found
  it with two functions; a test with one local class per program could not.
- **Deferred analysis reads committed parameter lists.** On #713, the exception-specification
  replay read a declaration copied by `Program::declared` before its item committed. A draft
  `SeqId<ParamSema>` happened to name a different parameter list in the global interner.
  - Do: read the committed member item for the relevant class specialization before using the
    global sequence interner. Check a parameter reference independently in the pattern and its
    replay when a name is found in the definition and lost after substitution.
  - Hit again on #828: a new pattern check in `declare` read `sem.params`, a draft sequence, and
    crashed. Pass the item's own `params` vector instead.
- **A function template specialization's identity includes its type.** `Sema::specialization`
  keys entities by template, arguments and type. On #828, the address path re-created a
  specialization with its resolved `noexcept` type while the call path kept the written one: one
  function became two (a split static local, or a duplicate symbol), with no diagnostic.
  - Do: resolve a specialization's exception specification on every path that selects it (call,
    member call, address), and only after selection ([over.over], [except.spec]/13); test a
    specialization that is both called and has its address taken, with a static local.

- **Check Unicode identifier boundaries in both language modes.** Compare the generated C23
  identifier sets with the pinned Unicode XID properties. Test C++ mathematical compatibility
  characters in the initial and continuing positions and keep positive controls for XID and
  fixed-width UCNs. Learned on #3439.

- **Use the same escape grammar when peeking and consuming.** In C23 a named
  or delimited escape outside a literal starts with a separate backslash
  preprocessing token. Check that identifier lookahead and token consumption
  agree on its position, and test the C++ spelling too. (#3892)

- **Unicode tables from Python, plus one UCD file.** Python's `unicodedata` (Unicode 17.0 in the
  pinned Python) gives categories, combining classes, decompositions, normalization and names;
  `str.isidentifier` implements XID_Start/XID_Continue. It cannot enumerate name aliases. The
  first version took them from the host's Perl (Unicode 13): 13 were missing, Linux had none,
  and a review caught it with the missing license notice.
  - Do: vendor the UCD file of the same version (`tools/unicode/ucd/`) with the Unicode License
    v3 (`src/lex/LICENSE.unicode`), and have the generator check the versions agree.
  - Learned on #40.

- **Check C23 keyword spellings in both language tables.** ISO/IEC 9899:2024
  and the public WG14 N3096 and N3220 §6.4.1 references identify the C keyword
  inventory. Check a shared word such as `static_assert` and a C identifier
  such as `class` in both tables. Append the C token kinds after existing
  kinds, including the OpenMP marker, to preserve ordinals. Keyword lookup
  supports the later preprocessing dispatch. (#3438, #3418)

- **`git pull` leaves submodules where they were.** After a libycxx bump, a checkout whose
  `deps/libycxx` was not updated built the old library and hit a GCC ICE that the bump had fixed.
  - Do: `tools/build` and `tools/test` run `tools/sync-submodules` first, so the pin is enforced
    rather than remembered.
  - Do: to build against a libycxx commit, commit the new pin before `tools/build`.
    `tools/sync-submodules` compares with `HEAD`, so a clean submodule checked out at an
    uncommitted commit is moved back to the old pin, and the build tests the old library: on #3809
    a 30-minute build under load did.
  - Learned on the α slice (#39), 2026-11-18, and #3809.

- **A helper whose "no" also means "not modelled" misleads its next caller.**
  `unique_public_base` returned null both for "no unique public base" and for "a polymorphic
  class, which the value conversions do not model". On #218 pointer convertibility read the
  null as "no", so `std::derived_from` was false for every polymorphic hierarchy (the review's
  P1).
  - Do: give a bounded query a tri-state result (`yes`, `no`, `unknown`), as `base_path` and
    `PointerConversion` now do, and let each caller decide what `unknown` means.
  - Learned on #218.

- **Order-dependent wrong bodies or false "redeclaration" errors: check entity identity first.**
  On #1417 two members of a class template that differed only in their trailing requires-clauses
  got one `EntityId`, because `Entities::identity` mixed `EntityRec::constraints` only for function
  templates. The first record published won, so whichever declaration came first supplied the
  other's body, and same-signature copy constructors were "redeclarations". Swapping the two
  declarations' order flipped the result, which is what pointed at identity.
  - Do: when a new property distinguishes declarations ([basic.scope.scope]/4), add it to
    `identity` in the same change, and test both declaration orders.
  - Learned on #1417.

- **`Program`'s per-entity maps hold only the items analysed so far.** Top-level items are
  analysed one group at a time and earlier ones only when asked (#947). So `class_items_` and
  `decls_` can miss an earlier definition. On #306 a second `struct O::I { … }` was accepted
  because the first had not been analysed. In-class checks passed, because `earlier_member`
  analyses the earlier members itself.
  - Do: call `ensure_declared(entity, item)` before reading these maps for an entity that no
    lookup reached, and test a redefinition across two top-level items.
  - The same review found that `is_complete` judged completeness by item order alone. The
    enclosing class's implicit constructor then treated its own nested class as incomplete and
    emitted an empty body. Test a construct that adds a later item inside an earlier one with a
    field of that type, not only with uses after the closing brace.
  - Learned on #306.

- **A constant-evaluation thunk must preserve the identity of a block-scope static.** Name it
  through its static entity, as the function body does. Check `constinit` initialization
  from its address, a `constexpr` read through that address, and rejection of the address
  of an automatic object.
  - Learned on #374.
- **A query that every lookup asks must not start analyses.** On #1150 a `Questions` hook that
  unqualified name lookup calls (`dependent_member_using`) ran `item_sema` on the class's using items
  to be sure they were recorded. On `<iostream>` it re-entered an item whose analysis was running
  (a contract violation in `item_sema`). The own tests all passed, and the crash was in a worker,
  so lldb showed no stack.
  - Do: have such a hook read only what is recorded, and rely on the order the definition
    analyses items in (member items before bodies). Run the `<iostream>` hello program after every
    change to lookup, not only the gate.
  - Learned on #1150.
- **Two items with the same `ItemId` share one index entry, and nothing reports it.** An item's id
  hashes its scope path, its declaration-part tokens and an ordinal among its siblings.
  `Program::make_index` keeps the first item for each id. The splitter's qualifier walk stopped
  at `>`, so the scope of the members of `basic_istream<C, T>::sentry` was just `sentry`, the same
  as for `basic_ostream`'s. Alike members such as `~sentry() {}` then mapped back to
  `basic_ostream`'s items. Every `basic_istream` input function ended in an uncaught
  `std::map::at` in `Program::instance`. The issue's header-free reductions missed it because
  their two classes' members were not declared alike.
  - Do: when a lookup keyed by (member item, class) misses, print the item's parent and the
    class's own member items. A member that points into a sibling class means colliding ids. Any
    scope component the splitter drops can cause such a collision.
  - Learned on #1892.

- **A new `ir::Flag` past the width of `ir::Flags` was dropped without a word.** On #1911 the
  17th flag, `bit_cast_padding`, was bit 16 of a 16-bit `Flags`: `bit()` returned 0, IR
  generation set it, and the interpreter never saw it. Tracing the store from irgen to the
  interpreter took half an hour.
  - Do: `ir::Flags` is now 32 bits with a `static_assert` that every `Flag` fits. When a flag
    seems to vanish between IR generation and evaluation, print `node.flags` at both ends first.
- **A back-end "unsupported type" can be a completeness rule the front end skips.** #2165
  reported an x86-64 ABI error for `void f(std::initializer_list<double>) {}`. The calling
  convention was fine. ycxx never required a definition's parameter types complete
  ([dcl.fct.def.general]/2), so the specialization stayed uninstantiated and reached the back
  end without a layout. The same gap accepted `struct X; void f(X) {}`.
  - Do: when the back end rejects a type only while nothing else uses it, check first which
    rule in the front end should have completed it, and test the incomplete non-template form
    against GCC and Clang too.
  - Learned on #2165.

- **A stale PR can hide a small fix that other work needs.** On #2156, `<map>` stopped at
  `pair.hpp:224`: the mangler took a member template's own value parameters to be at depth 0.
  The 3-line fix had sat for a day in #2136, a large PR that conflicted with `main`, while other
  PRs re-fixed its overlapping parts.
  - Do: before you reduce a blocker, grep the open PRs' diffs for the message's code path. When a
    large PR goes stale, land its independent pieces on their own, one PR each.
  - Learned on #2136.

- **Check a fix against the program that failed, not only its reduction.** #2186 reduced
  `std::map`'s `rbegin() != rend()` to `x != y` on a hidden friend and fixed that. The header
  compares `__x.base() != y.base()`: a member call, which was not marked type-dependent, so it
  still got no ADL at instantiation. The fix for that had been in #2136 for a day.
  - Do: before you close a reduced bug, rerun the original program. When it still fails, reduce
    again from it.
  - Learned on #2136.

- **A stale PR's helper may already be done another way on `main`.** #2152 extended #2136's
  `braced_lists_non_deduced` to member calls. Meanwhile #2177 had made `Templates::deduce_call`
  treat a list as a non-deduced context, so the member-call port needed only the free-call path's
  `deduces_array_from_list` check, hoisted into a member, and none of #2136's helper.
  - Do: before you port a helper from a stale PR, read how `main` now handles the same case in
    the neighbouring path, and follow that.
  - Learned on #1786.

- **Look for an open PR on the issue a new one was split from.** #2395 was filed from the header
  matrix as a new issue. #1594, which it narrows, already had an open PR (#2128) doing the same
  work. The fix was derived again, down to the same bug: the second partial was registered under
  the first. Both PRs then raced to `main`, and #2430 had to fold its version into #2128's.
  - Do: before you reduce an issue, search the open PRs on the same construct
    (`gh api -X GET search/issues -f q='repo:yrashk/ycxx is:pr is:open <construct>'`) and the
    issue it was split from.
  - Do: give a new declaration form the path its kind already has, with a flag, rather than a copy
    of it. #2128's `static_member_partial` copied `static_member_template` and lost its deduced
    type (`static constexpr auto v<T*> = 2.5;`). `static_member_template` with the partial's
    entity keeps it.
  - Learned on #2395.

- **Rank by trial when the ranking would repeat the initialization.** On #231, ranking a braced
  list against `std::pair`'s constructor templates looked like it needed deduction per candidate
  inside `constructor_ics`. `converting_constructor_ics` already ranked one argument against such
  classes with a trial copy-initialization (#2129). A trial copy-list-initialization did the same
  for lists, in about twenty lines, and it agrees with what initialization will select.
  - Do: before you model a conversion in the ranking code, look for a `trial_initialization` use
    for the same shape. Return none when the trial reports something it cannot classify, so a gap
    in the initialization shows as unsupported and not as a wrong choice.
  - Do: test the ranking with an ambiguous pair as well as a winning one. A trial inherits the
    initialization's own gaps: #2474 turns an ambiguity into a choice.
  - Learned on #231.
- **Rank the result after identifying its conversion function.** Comparing reference
  qualifications alone picked a winner between different conversion functions. Dropping the
  result's standard conversion made an exact reference binding tie with a base conversion,
  and a promotion tie with a conversion.
  - Do carry both the selected function and its deduced arguments into overload ranking.
    Reuse the standard conversion sequence already computed for its result. Exercise the
    chosen overload at runtime and check ambiguity between distinct specializations.
  - Learned on #2714.
- **A member alias template's fold needs the enclosing class context.** Replaying the alias's
  type-id needs the lexical class and its arguments as well as the alias template's arguments.
  Test an enclosing alias in the fold and cover true, false and empty packs. (#3052)

- **A new kind of member template inherits every check written for the old one.** Member alias
  templates were the only member templates whose template-id is a type, and six lookup sites
  tested `kind == type_alias && template_` to mean "a member type template". A member class
  template passed through each of them as a plain class: `M<int> x;` in the class parsed `M` as a
  type and failed at the `<`, while `O::M<int>` and uses in member bodies already worked.
  - Do: before routing a new entity kind through an existing path, grep the path's checks for the
    old kind (`DeclKind::type_alias && … template_`) and name the shared idea in one predicate
    (`Sema::is_member_type_template`). Probe the new kind in every place a name can appear: in the
    class, in a member body, in a default member initializer, qualified and as a base.
  - Learned on #340.
- **A template-head before a class-head can belong to the enclosing class.** #2535 sent every
  templated member class head (`member_class && template_`) to the new member class template path.
  That also caught `template<class C, class T> class basic_ostream<C, T>::sentry { … }`, where the
  head is the class template's, and every program that includes `<ostream>` failed. Only the new
  tests had been run before the push. The 1,200 tests in `own/templates` and `own/classes` take 20
  seconds and fail on it at once (`nested-record/`).
  - Do: key a new declaration path on where the declaration is (`nested`), not on flags that other
    forms share. Before pushing a parser change, run the whole test directories of the areas it
    touches, not only the new tests.
  - Learned on #340 (#2535).

- **Never pass an out-parameter and its value in one call.** On #285,
  `check_base_path(object, owner, base_path(entity, owner, paths), paths, at_)` reported every
  base as ambiguous. GCC evaluated the by-value `paths` before the `base_path` call that sets it,
  so the count was 0. Function arguments are indeterminately sequenced ([expr.call]/7).
  - Do: call the function with the out-parameter in a statement of its own, then pass the result
    and the out-parameter.
  - Learned on #285.

- **Re-run an issue's "this form works" control before scoping the fix.** #2474 said
  list-initialization dropped only a constructor *template* whose parameter needs a user-defined
  conversion, and that an ordinary `Box(int, A)` worked. On `main` the ordinary form failed too:
  list-initialization allowed no user-defined conversion for any constructor argument, a
  restriction [over.best.ics]/4 imposes only on copy-initialization and a sole nested list. The
  one-line fix also made the draft's [dcl.init.list] example 9 pass.
  - Do: compile the issue's control case along with the failing one before reading the code, and
    search for the narrowest flag that names the form (`constructor_argument_conversions_`).
  - Learned on #2474.

- **A predicate named after a standard term implements the whole definition, or callers patch
  around it.** `Sema::is_aggregate` ignored access, so the evaluator, parenthesized aggregate
  initialization and `implicit_lifetime` each added their own public-field check, and ycxx
  accepted `N n{1}` for a class with a private member (#2531). The fix in the predicate was three
  lines. Its one real cost was the path a non-aggregate without constructors takes in
  `list_init`.
  - Do: when a caller adds a condition to a standard-named predicate, fix the predicate instead
    and check what its callers do with the corrected answer.
  - Learned on #2531.

- **An early return for a case that could not happen outlives the reason for it.** On #340,
  `Sema::enclosing_class` returned none for every class specialization, because when it was
  written no specialization was a member of a class. Member class templates of class templates
  made that possible. The guard hid the enclosing class from their members, and the errors named
  something else: `friend view;` "needs a type specifier", and `int g(O& o) { … }` was read as a
  variable, so the call `x.g(*this)` reported "called object of type 'int'".
  - Do: when a new form of entity appears (here, a specialization scoped in a class), grep the
    predicates on its record (`templ != EntityId::none`) for early returns that assumed it could
    not exist. When an error names a call or a type specifier, first check that the declaration
    it rests on parsed as one: a parameter whose type did not resolve turns a function into a
    variable.
  - Learned on #340.

- **A peer coroutine's promise can be initialized from the coroutine's arguments.** The
  coroutine-handle peer test read garbage promise values (3, then 41) under Clang. GCC 16.2 and
  Clang 23 both initialize an aggregate promise from the coroutine's arguments with parentheses,
  where [dcl.fct.def.coroutine] looks for a viable constructor. A promise with no user-provided
  constructor took the `limit` argument as its first member.
  - Do: give promise types in peer files a user-provided default constructor unless the test is
    about promise construction. Record the aggregate case in `docs/compatibility.toml` with the
    front-end slice.
  - Learned on #318.

- **An oracle accepting a value does not show what it computes from it.** A probe showed GCC and
  Clang both accept `__builtin_coro_promise(p, 3, false)`, and #318 first allowed any alignment
  with offsets rounded up to a multiple of it. A run test of the offsets showed that both give 16
  for 3, not 18, and that they disagree with each other from 20 upwards.
  - Do: when relaxing a check because the oracles accept an input, print what each computes from
    a range of such inputs before choosing the behaviour.
  - Learned on #318.

- **Delete a "not supported yet" gate and test before writing the feature behind it.** `<regex>`
  failed only on `enum { … } kind = __chr;`. The issue was filed as a missing parser form. But
  `enum_declarators` already parsed and declared the declarators of named enumerations, in a
  namespace and in a class. A four-line gate rejected them only for unnamed ones, a guard left
  from when unnamed enumerations were first added. Removing it was the whole fix.
  - Do: when a diagnostic says "not supported yet", find the gate that emits it, remove it in a
    scratch build, and run the form and its neighbours before designing anything.
  - Learned on #2595.

- **A disambiguation rule that lists tokens should list the whole grammar class.**
  `Parser::params_ahead` reads `T(x)` inside `S s(T(x))` as an initializer when `x` begins with
  a literal, `+` or `-`, which no declarator can start with. It did not know the other expression
  keywords, so `const month_day __v(month(static_cast<unsigned>(r.m)), …);` in `<chrono>`
  declared a function (#2598). Each such case was added only when a header met it.
  - Do: when a rule says "no declarator begins with X", check [dcl.decl.general] and list every
    token that cannot begin one, with a test for each.
  - Learned on #2598.

- **Draft the lowering's walk before the node it reads is fixed.** #318's front-end slice
  stored a coroutine as `CoroutineBody`, with the calls irgen makes as parts. Only when the
  lowering slice walked those parts did it turn out that flowing off the end needs
  `promise.return_void()` as a part of its own, which sema had checked and then dropped. Every
  branch stacked on the front end had to be rebased onto the changed node.
  - Do: when one slice adds a node and a later slice lowers it, write a rough version of the
    lowering's walk over every part before the node's PR opens, even if it does not compile yet.
  - Learned on #318.

- **A constant expression inside a type reads like a template argument, or its dependence is
  lost.** `Ts...[J::value]` worked in requires-clauses and member aliases but failed in return
  types, default template arguments and noexcept-specifiers, which is where libycxx's `variant`
  has it. The pack-index-specifier parsed its index as a plain constant expression, so only a
  lone parameter or a literal survived into the type. Reading it with
  `in_template_value_argument_` set, as a template argument is read, kept `J::value`, `idx<J>`
  and `sizeof...(T) - 1` as `VDep*` values; the mangler then needed one branch to write them as
  expressions, which GCC and Clang already agreed on.
  - Do: when a type holds an expression (a pack index, an array bound, a `noexcept`), read it as a
    template value argument is read, and probe it in a signature, not only in a body or alias.
    When a reduced test fails on a second gap (here a dependent `__is_constructible` in a default
    template argument, #2616), file that gap and rewrite the test the way the library spells it.
  - Learned on #297.

- **A class item's order can differ from its declarators' order.** In a typedef with a class
  definition, the item precedes its members, but the typedef names are declared after the body.
  - Do: check lookup from a nested class member against an outer declaration of the same name,
    and check that each typedef name becomes visible after its declarator. Replace tests that
    expected this spelling to be unsupported with a matching cold and incremental accept case.
  - Learned on #180.

- **A function-try-block can protect work outside the written compound statement.** Its handlers
  also cover a constructor's member initializers or a destructor's subobject destruction.
  - Do: keep those operations inside the protected region, and verify that the handler sees
    the function's parameters and obeys its separate return and rethrow rules.
  - Learned on #2651.

- **A partial feature can pick a different overload without any error.** The first version of
  inherited constructors added only the nominated base's own constructors. `struct C : B { using
  B::B; }` with `B : A { using A::A; B(long); }` compiled, and `C(1)` silently ran `B(long)`
  instead of `A(int)`, which B inherits. Only the draft example with two inheritance paths
  showed that the base's inherited constructors are among those it names. The symbol names
  had the same problem: precomputing `CI1 1B` as a string hid the base from the substitution
  table, and that only showed in a signature that names the base again (`B(B*, int)` is
  `CI11BEPS0_i` for GCC).
  - Review then found the /9 exclusion inverted. A copy ran a forwarding template, and only a
    run-time test that recorded which constructor ran could show it. The draft example was an
    accept test that passed for an unrelated reason.
  - Do: for a feature that adds overload candidates, run each draft example of its clauses and a
    case where two candidates differ only by conversion, and check at run time which one ran, not
    just that it compiles. Test each rule that removes candidates from both sides: one case it
    removes and one it keeps. Check the other initialization forms too (copy-initialization, a
    by-value argument, a return). For a new name component, probe a signature that repeats it,
    with a namespaced and a template base, in every `-fcompat` mode.
  - The second review found that a derived constructor template with other constraints hid the
    base's: hiding used the helper that partial ordering uses, which ignores constraints. Do:
    decide hiding and correspondence by the identity redeclarations use (`EntityRec::head` and
    `constraints`), never a looser helper. Test both sides: a different type-constraint or
    requires-clause keeps the base's template, and the same ones hide it.
  - Learned on #308.

- **A new conversion rule must reach every implicit conversion, not only `convert`.** #2302 made
  a lower-rank floating conversion explicit-only in `Sema::convert` and `Sema::ics`. Compound
  assignment converts only its right operand to the computation type and never converted the
  result back, so `F32 x; x += 1.0;` still compiled. Before #2302 every arithmetic pair converted
  implicitly, so no one had needed that check.
  - Do: when a conversion stops being implicit, grep for each place that computes a type
    without calling `convert` (compound assignment, list initialization) and add a reject
    test for each.
  - Learned on #2329.

- **A directive may change a function with every C++ token preserved.** In the OpenMP design,
  `-E` retained pragmas separately while item identity hashed C++ body tokens. An edit to a
  reduction clause could therefore leave a cached body eligible for reuse. Hash the expanded
  directive and its placement in the body, and test a macro edit whose only use is in the
  directive. Keep its source range on the diagnostic and debug paths. Learned on #2721.

- **A generic lambda's specialization rebuilds its frame from the closure, not the definition.**
  A capture of a constant reads as the constant's value through `LambdaFrame::const_fields`,
  which `add_capture` fills while the lambda is defined. `open_generic` rebuilt the frame from the
  closure's `ClassRec` and lost that map, so `E<i>` in `[&](auto) { ... }` was "not a constant"
  only once a call instantiated it. An uncalled generic lambda compiled. The same capture in a
  template's definition was not marked value-dependent, unlike the constant itself. Together they
  made `<thread>` fail with 32 errors.
  - Do: when a frame or scope gains per-capture or per-local state, check that both replay paths
    rebuild it: a generic lambda's specialization (`open_generic`, `GenericClosure`) and the
    pattern analysed again for each template instantiation. Test each through a call, not just a
    definition.
  - Review found the first fix matching fields to the enclosing constants by name. An
    init-capture `[i = 5]` then read the enclosing `constexpr i`, which compiled to the wrong value
    with no error. Do: carry such state by field index from the definition (`GenericClosure`,
    `ClosureDef`), never rebuild it by name, and test an init-capture that shadows the constant.
  - Learned on #2783.

- **Macro recovery follows the rejected token through argument substitution.** Distinct tokens
  in one expansion can share an outer source location. Matching that location can miss the
  recovered name or suppress an independent error.
  - Do: carry the recovery mark with the token that survives the rejected call. Check an
    independent use of the same name inside the same outer expansion.
  - Learned on #2232.

- **Check omitted reference defaults while validating their declarations.** An aggregate can
  omit an earlier valid reference initializer and a later recursive one. A runtime replay
  limitation on the first can hide the required diagnostic for the second.
  - Use the declaration's semantic replay to reach the later initializer. Cover a recursive
    omission and an omission that selects a different default. Learned on #2865.

- **Class deduction uses candidates with no function entity.** A guide's underlying overload
  candidate can have no entity even when a constructor or explicit deduction guide was written.
  - Carry the source of the candidate independently of its semantic identity. Count tokens in
    semantic ranges, and preserve the initializer and guide locations when the source moves.
  - Report crossed conversion rankings as ambiguous deduction. Learned on #2632.

- **The explicit object participates in deduction before the arguments written in the call.**
  Count the written arguments after the object, and say when deduction failed on the object itself.
  Use a second viable overload to check that trial failures stay silent. Learned on #2982.

- **Keep a source range for every matching AST occurrence.** Two identical calls can share
  one interned node. Walk with `ast::Red` and keep its item-relative range with each match.
  Exercise the same call twice in one body to check that both locations survive.

- **Fetch build configuration through the request input.** Engine query keys are structural
  and at most 32 bytes. Key source checks by request ID and unit index, then fetch `BuildIn`
  for the rule vector. Move a finding by editing one source and check that other units reuse
  their findings. Learned on #3409.

- **Keep catalog parsing in its own module implementation.** The planner needs only the
  catalog's public value types and parser declaration. Importing the compiler pipeline into
  the planner triggered a GCC 16.2 module crash while instantiating its file reader.
  Learned on #3409.

- **An out-of-class definition can supply a static member array's bound.** Class lookup finds
  the in-class declaration, whose array type still has an unknown bound. Read the definition at
  the point where the member is used. For a class template, reuse its static member
  instantiation. Test `sizeof` on each side of the definition and test an element address taken
  before it. Learned on #1773.

- **A scoped handler rejection can involve two different source sites.** Keep the written
  binding argument for an invalid construction and retain the original successful binding
  when a later use aliases the handler. If verification rejects the wrapper itself, show its
  definition when the compiler has one. Learned on #3464.
- **A generic lambda body can already own the return deduction failure.** Keep the call site
  that required the body and attach it to the original error. An unevaluated call to a lambda
  with a written return type may use the signature without needing the body. Learned on #3450.
- **`function_ir: Dependent ...` means a type survived substitution.** An instantiated body
  reached code generation with a dependent type. Reduce by swapping one spelling at a time: the
  injected-class-name for `C<T>`, a member function template for a plain member, a parameter for a
  local. The variant that passes names the substitution path. On #3733, `rebind<C>` failed and
  `rebind<C<T>>` passed: `substitute_arg` returned a template argument with a known template
  unchanged, though its class was still the dependent `C<T>`. Learned on #3733.
- **A library header can hide a feature behind a macro ycxx does not define.** On #294, `typeid`
  worked, yet `std::any::type()` stayed undeclared: libycxx enables its RTTI paths only with
  `__cpp_rtti` or `__GXX_RTTI`, and ycxx defines neither. Defining a macro turns on every header
  path behind it at once, and `exception_ptr` then needed a `dynamic_cast` ycxx refuses.
  - Do: before a predefined macro changes, measure its flip with `tools/header-sweep/header-sweep
    --flag=-D<macro>=<value> used` against a run without the flag, and file what regresses.
  - Learned on #294 (#3748).
- **A constant address of an object the interpreter cannot lay out needs an opaque record.**
  `&typeid(T)` failed with "the interpreter does not evaluate this constant yet": `std::type_info`
  is a dynamic class with a field, which `evaluation_record_layout` refuses. Only its address and
  identity matter, so the host (`Program::global`) describes it with a record that has no fields
  and is not usable, and the interpreter makes it a constexpr-unknown object.
  - Do: for an object outside the evaluation whose members are never read, return a `GlobalVar`
    with a `record` and no value instead of widening the dynamic-class layout rules.
  - Learned on #294.
- **"cannot convert 'T' to 'T'" with two identical types is often language linkage, and the fix
  can be in the library.** The `<cstdlib>` sweep program failed with this message for
  `std::qsort(…, cmp)`. In `spec` mode a C function type differs from the C++ one
  (`function-type-language-linkage` in `docs/compatibility.toml`), and the draft covers that
  with a second, C++-linkage overload of `qsort`, `bsearch`, `atexit` and `at_quick_exit`,
  which libycxx lacks (#3809). Changing ycxx would have broken the recorded `spec` behavior.
  - Do: reproduce with `-fcompat=gcc` and `-fcompat=clang`. If those accept it, look for an
    `extern "C"` declaration and check the draft's library synopsis before touching sema.
  - Learned on #3714.
- **A synthesized function's entity scope is not always its class.** The implicit `==` of a
  friend `<=>` (#1196) is a namespace member, and the emitters read the class from
  `entities.rec(decl.entity).scope`, which crashed `unit_of` on `Entities::rec(none)`.
  - Do: ask `Program::synthesized_class` for a `Synthesized`'s class.
  - Learned on #1196.

- **Read the error's own words before reducing the library around it.** `views::split(s, ',')`
  reported "called object of type 'unsigned int' is not a function": the template template
  parameter `_View` in `_View(e, f)` was read as an expression, not as a deduced class type, which
  pointed straight at `deducible_template` refusing template parameters. The same gap failed
  `ranges::to<std::vector>` as a static assertion two headers away. A short reduction of the
  callee's requires-clause, with GCC and Clang, found both in one step (#3718).

- **Test integer constant types across bases and suffixes.** The first
  representable builtin type can differ across decimal and nondecimal
  spellings of the same value. Assert type identity because `long` and
  `long long` can have the same width. [#3480](https://github.com/yrashk/ycxx/issues/3480)

- **Keep builtin classification independent of the diagnostic location.**
  The common classifier resolves an unordered multiset and distinguishes
  repetition from incompatible specifiers. C++ uses that result after the
  declaration specifier sequence. A C caller can locate the first invalid
  prefix because every nonempty subset of a valid ordinary multiset is valid.
  [#3965](https://github.com/yrashk/ycxx/issues/3965)

- **Use the including source language when promoting identifiers.** Macro
  replacement and included files supply preprocessing tokens. Select their
  final keyword vocabulary at translation-unit promotion, and keep the
  dynamic exception specification rewrite in C++ mode. [#3418](https://github.com/yrashk/ycxx/issues/3418)

- **Keep the C text entry separate from frontend token production.** Both
  entries can use the shared phase-4 runner and its session cache. Exercise
  `-E` and semantic requests on the same named source to check that the text
  path can render C tokens while the semantic guard still rejects them (#4061).

- **Re-lex rendered C token boundaries.** Expanding `P` to `1` in `P'a'`
  leaves a number and a character constant. Joining their spellings can extend
  the number with an apostrophe and a nondigit. Compare the original and rendered
  preprocessing token streams, including an escape that needs no separator (#4059).

- **Check both dimensions of prepared-source isolation.** The C23 splice rule and the
  C++ rule can produce different logical text and source maps from the same bytes (#3441).
  Use different artifact paths and put the effective rule in the root query key so a
  valid artifact moved to the other path is rejected. Replay each order in fresh processes
  and check that a warm import keeps the same artifact.

- **Check C first declarations and definitions in separate orders.** Put one
  object's extern declaration before another object's definition. Changing
  the extern's position moves the source declaration without moving either
  emitted definition. A later initialized definition supersedes a tentative
  one and retains its own source location. [#3547](https://github.com/yrashk/ycxx/issues/3547)

- **Preserve a C object reference until lvalue conversion.** Use the same
  entity for the written identifier, the earlier declaration, and the native
  symbol. Include a nearer pointer parameter with the same name so the test
  catches fallback to the outer int. [#3558](https://github.com/yrashk/ycxx/issues/3558)

- **Check C integer constant-expression operands before running the shared interpreter.** A
  mutable object is ineligible even as the skipped operand of `||`. An otherwise eligible division
  by zero or signed overflow fails only when evaluated. Test false assertions separately to verify
  that a valid zero retains the written message. A passing assertion contributes no native object or
  function (#3574).

- **Test source form independently of token positions.** C generic selection
  and ordinary parentheses can share a single sequenced child. Give both
  nodes the same child, offset and width in the interner test so only the
  form can distinguish their fingerprints. [#3566](https://github.com/yrashk/ycxx/issues/3566)

- **Compare enum pointer referent CV before looking up the compatible integer.**
  Preserve a direct formal's written typedef and the qualified nominal
  referent. Compare each earlier adjusted signature before keeping the enum
  pointer in a compatible mixed composite. Gate calls, including null
  arguments, and guard an integer-first group that already has a use or body.
  [#3883](https://github.com/yrashk/ycxx/issues/3883)

## Evidence and tests

- **Test the pointer guard separately from the guarded field.** A passing
  `!p->callback` test can hide a rejected `!p`. Check both forms in the
  same short circuit and use an opaque pointee to prove that testing the
  parameter needs no layout. A header-only callback change in #4455 exposed
  this distinction (#3928).

- **Check preprocessing acceptance without diagnostic pattern matching.**
  Require a single literal no-diagnostics comment and a successful reference
  run with empty stderr. Leave recipes that require diagnostic wording
  unsupported under DECISIONS §2.4. Learned on #3426.

- **Validate external test operands in their original positions.** Removing
  `%s` before checking a Clang invocation made `-o %s -` look like the
  allowed `-o -`. Check the operand before substituting the authenticated
  input. Learned on #3426.

- **Make a mixed-language peer test prove both language modes.** A C23 companion can check
  `__STDC_VERSION__` and `__cplusplus` before exporting an ordinary C symbol. Give its C++
  companion the same filename stem and call both functions to expose peer object overwrites.
  [#3786](https://github.com/yrashk/ycxx/issues/3786)

- **Replay a resource lookup in its original search path.** An explicit
  resource directory can select different bytes from an identically spelled
  include. Replay lookups and misses against the same ordered directories.
  Track the contents of the selected resource separately. [#473](https://github.com/yrashk/ycxx/issues/473)

- **A codegen error at a function's opening brace names no expression: bisect the body.**
  `ranges` failed with "CtorCall as a class prvalue" at `operator++`'s `{`. Deleting statements
  from a library-free copy found `next = {a, b}`, a trivial class assignment from a constructor
  call that `Gen::assign_class` did not materialize, unrelated to the change that exposed it.
  Reproduce such an error on main's binary before blaming the branch (#3718).

- **An included region's diagnostics can depend on the enclosing module group.** Moving
  the same include across a module declaration changes whether its import is permitted.
  Include the enclosing group in the included region's cache identity, even for nested
  headers with identical file contents and macro inputs. Learned on #3130.

- **Ordered module tests must pass the interface to the importer.** The native provider's object
  alone left the importer with no configured interface. Precompile supported primary interfaces
  in order, map their artifacts for the following units, and check the object and importer together
  in the linked program. (#3946)

- **An implementation unit also depends on its compiled primary.** Its module declaration
  obtains the supported exports through the same configured provider resolution as a written
  import. Check source removal, dependency files and stale object pairing on that implicit edge. (#3947)
- **A compiled interface needs names and types that survive the producing process.**
  Project declaration and type handles to builtin kinds and qualified names before serializing.
  Check stable bytes after body edits and different bytes after a header changes the signature.
  Load by the configured path through the session file table so edits at the same path
  invalidate the importer in the same daemon.
  Learned on #2878.

- **A configured interface can publish a provider-owned declaration at a local import point.**
  Keep the provider's entity for lookup, type information and native mangling. Use an importer
  item for its lookup position so the parser never tries to index the provider's source items
  in the consumer. Learned on #2852.

- **Same-module lookup needs the provider's binding and definition state.** A friend first
  declared in a class can have module linkage without an ordinary namespace binding. A later
  provider redeclaration can add a reachable definition. Project ordinary bindings and retain
  their definition state for semantic checks. Emit the imported functions as references in the
  implementation object. Learned on #2892.

- **An implicit import shares its location with the module declaration.** Saved graph
  validation needs to allow those two records at one site, check that they describe the same
  ordinary implementation declaration, and reject two import records at the same site.
  Learned on #2892.

- **Check the written cycle before resolving a re-export.** Use `ModuleProviders` to diagnose
  a cyclic import at its source location before asking for the provider's semantic bindings.
  Close and reopen the cycle in the same daemon to check both rejection and recovery.
  Learned on #2892 and #2874.

- **Header operand whitespace can change which file is found.** Give each spelling a
  different macro value and check that textual includes, header imports and `__has_include`
  resolve the same reconstructed name in each mode. Keep a written header name as a control.
  Learned on #3949.

- **A fresh importer analysis can still reuse stale declaration groups.** Its engine cell
  can have a different provider set while the group cache still sees the same source and
  preprocessing configuration. Keep preprocessing shared and scope semantic reuse to the
  provider context. Select that context from the same preprocessed tokens as sema.
  The physical provider report's diagnostic dependencies caused a second diagnostic
  projection to run on ordinary edits. Learned on #2852.

- **Configured module edges are shared across output names.** A request ID also describes
  the output and compilation stage. Key the provider query by the ordered configured sources
  so builds for different outputs can share it. Check provider reuse and the physical report
  in the same resident session. Learned on #2852.

- **Cache regressions can inspect the query graph directly.** For the configured importer,
  check the typed dependencies from syntax checking and linking and compare their semantic
  cell's execution count. A trace label or an outcome other than `executed` is insufficient
  evidence of reuse because a cutoff also runs the query. Learned on #2903.

- **Verify mapped fixture sources before enabling their test stage.** Compare the
  original blobs and validate their clause IDs against the pinned draft. Record
  a multi-source case as unmeasured until the runner registers and executes it,
  even when all its companion files are present. (#3425)

- **Copy the main binary before the first change when a sweep will judge the work.** On #1269 the
  header sweep's first errors for `algorithm`, `ranges` and `utility` stayed the same after the
  fix, and only main's binary could tell whether they were new: that took checking `src` out of
  main again and a second incremental build in the one build directory. The errors were old, and
  the fixed forms showed only in the full error list and in reduced programs.
  - Do: after the first `tools/build`, `cp build/bin/ycxx` to the scratchpad, and run the sweep
    with `--ycxx <copy>` next to your build's. Compare the whole error list, not the first error.

- **Give each PEER template a distinct dependent expression.** Clang 23 writes a dependent
  expression equivalent to an earlier one in the translation unit as the earlier one:
  `-> decltype(::S::call(a...))` after `-> decltype(S::call(a...))` lost its `gs` in the peer's
  reference, and the link failed though both compilers were right alone. Compare each
  signature's symbol with `nm` in a file of its own before writing the peer. (#1115)

- **Module coverage claims need the tested stage and witness.** A provider can pass syntax
  checking and fail during interface emission. A standard-library consumer can demonstrate
  one global name and one absent macro.
  - Record syntax, interface or object emission, and separate consumption at the stage that
    ran. Name the exact declarations or macros used in a probe. Learned on #2864.

- **The function name's language linkage can differ for equal function types.** GCC and Clang
  modes merge C and C++ function types. Include C function name linkage in the entity identity
  so a resident edit cannot retain the previous mangling. Learned on #3954.

- **Trace metadata can push a related span below a short test viewport.** Give a fixture that
  checks both source excerpts room for the metadata and the full report. Keep the assertions
  on the selected event and both colored underlines. Learned on #3472.

- **A reject fixture can accept an unrelated error on the expected line.** The lambda-deduction
  example's `sizeof` was unsupported on the line that also held the invalid lambda body.
  The old fixture reported XPASS after the trailing-return case was fixed, even though the
  default argument could never be used.
  - Put the code that should trigger the diagnostic on a separate line and exercise a valid
    use of the same mechanism. Learned on #2349.

- **Keep printed example counts independent of runnable fixture counts.** One WG14
  marker can introduce several independent fragments, alternatives, or a resource.
  Keep one catalogue entry per marker and attach each selected fragment or adapter
  to that entry's ID. Read the full printed interval before deciding whether it needs
  separate translations. Record typographic changes in the runnable adaptation and
  preserve the archived spelling. [#3772](https://github.com/yrashk/ycxx/issues/3772)

- **A multi-source fixture must exercise the link.** In #3448 the C23
  fixture reused the ordered driver path to compile each source to an
  object. Removing the provider from the manifest left the caller valid
  and made the link fail at its unresolved symbol.

- **A linear function parameter has no local acquisition expression.** Keep the exit as the
  primary span and locate the incoming owner on the function definition's signature. Test the
  same related range in cached diagnostics, the editor, and the selected trace event. Learned
  on #3169.

- **Check inventory identity before resolving a fixture.** A parent-path component
  can turn a second reference into the same fixture. Validate canonical IDs before
  filesystem lookup and reject symbolic aliases that the fixture runner skips.
  Enforce a passive schema's empty observations so its configured matrix cannot
  acquire unverified results. [#3425](https://github.com/yrashk/ycxx/issues/3425)

- **A rejected source can produce extra recovery errors.** The first C23 runner check (#3434)
  found a correct GCC rejection followed by another error when the fixture used the invalid
  declaration. Keep a single-constraint fixture independent of the failed declaration so its
  marked error locations check the language rule across compilers.

- **A process exit code can lose the high bits of a failure mask.** Two virtual-base fixtures
  returned a bitmask with bits at 256 and above. Those checks failed while the process
  reported success. Named observations revealed an incorrect expectation on both compilers
  and a separate copy defect on ycxx.
  - Do: report each observation and use a nonzero exit status small enough to survive
    process exit. Compare surprise failures on the oracle before treating them as compiler bugs.
  - Learned on #2712.

- **Reference binding needs the conversion function's result before value conversion.** The
  fallback in [dcl.init.ref]/5.4.1 uses the non-reference copy-initialization rules to pick a
  function. The binding then sees that function's result with its own type and value category.
  Converting it to the destination's value type first permitted moves from related lvalues and
  dropped qualifications from a const class prvalue.
  - Keep the selected result intact and test both a related lvalue that must be rejected and an
    unrelated one that can undergo a standard conversion. Before materializing a class prvalue,
    run the normal object checks. The full fixture run caught an incomplete class result that
    the focused reference tests did not exercise. Learned on #2694 and #2838.

- **Compile shared fixtures from their original paths.** The int128 and daemon compatibility
  CTests copied fixtures to temporary directories and lost their relative includes of the
  runtime check helper.
  - Do: keep objects and executables in the temporary directory and pass source paths
    from the fixture directory.
  - Learned on #2712.

- **Preprocessed source can resemble a diagnostic.** A C23 external test's expanded text can
  contain a file-and-line error spelling. Use the compiler's stderr to classify a rejected
  preprocessing request. Keep stdout and the exact upstream options in the transcript. Separate
  header-version disagreements from core language results when recording the case. Learned on
  #3426.

- **A layout test that compares with the peer catches what hard-coded offsets miss.** #2542's
  bug was silent: a class with virtual bases dropped its virtual bases' empty subobjects as a
  member, so a later `[[no_unique_address]] E` shared an address and nothing failed. The fix
  needed two views of one class, as a base and as a complete object. One probe printing sizes
  and offsets under GCC, Clang and ycxx in each mode found 11 of 19 classes wrong in minutes.
  The test then became one macro that measures every class, expanded in the test and in its
  Clang or GCC peer, so each value is checked against whichever oracle runs it.
  - Do: for a layout change, measure the same classes in the test and its peer and compare them
    all, instead of writing down offsets for one target.
  - Do: when a layout fact differs between a class as a base and as a complete object, test it as
    a member, an array element, a `[[no_unique_address]]` member and a base.
  - Learned on #2542.

- **Run a builtin test through both oracles before ycxx reads it.** On #2630, the first
  `gnu-atomics-pointer.run.cpp` failed three times for reasons unrelated to the feature. ycxx
  rejected the C-style cast `(char*)p` (#199). GCC rejected a function as the value of
  `__atomic_exchange_n`, where Clang converts it. Each failure meant another round of edits and
  rebuilds. The GCC behaviour also had to be recorded in the compatibility row.
  - Do: compile a new builtin test with GCC and Clang first. Keep its arithmetic to forms ycxx
    already accepts (`sizeof` multiples instead of casts between pointer types), and name each
    oracle split in `docs/compatibility.toml` as it is found.
  - Learned on #2630.

- **Check which node reaches the lowering before writing a branch for it.** On #740,
  `out[g] = c ? Cap{…} : Cap{…}` failed in `class_source`. A new branch in `assign_class` for a
  conditional right operand built cleanly and changed nothing: sema binds the trivial copy
  assignment's reference parameter first, so the operand reaching IR was a `Materialize` of the
  conditional, lowered by `materialize`. One rebuild cycle was lost. The fix went into
  `materialize`, which also covers every other temporary materialized from a selection.
  - Do: before adding a lowering case, print the node kind at the failing site, or read the sema
    function that builds the node, and fix the most general place that sees it.
  - Learned on #740.

- **When a header error does not reproduce by hand, vary the caller before the callee.**
  `<filesystem>`'s "default arguments of templates are not supported yet" sat on
  `path::string<C, T, A>(const A& = A())`. Six hand-written callees with the same default all
  compiled, because each was called from an ordinary function. A line delta of the header ran for
  over an hour. Moving the same call into a function template reproduced it at once. The header
  makes the call from `operator<<`, a template, with dependent explicit arguments.
  - Do: when a callee copied from a header works, rewrite the call the way the header makes it: in a
    template definition, with dependent or explicit arguments, through an object or a qualified
    name. Do this before starting a delta reduction.
  - Learned on #2596.

- **A broad gate can hide a wider gap than the issue that names it.** #1780 listed "the implicit
  copy assignment of classes with virtual bases" as its last step. The gate behind it,
  `layout_requires_virtual_support`, also refused the implicit assignment of every polymorphic
  class. A one-class probe without virtual bases showed this before any code was written, and the
  fix covered both cases in one place.
  - Do: before you implement a gated case, probe the nearest case the gate also covers. When the
    probe fails too, fix the general case and test both.
  - Learned on #1780.

- **A Linux XPASS does not clear a marker on macOS.** #2126 removed the XFAILs of
  `draft/temp/temp.arg.general-1.accept.cpp` and `draft/over/over.ics.list-2.reject.cpp` because
  they passed on Linux. Both include `<complex>`, which on macOS reaches the SDK's `math.h` and its
  `_Float16` declarations, so main turned red on darwin-arm64 only. The local gates run on Linux
  and could not see it.
  - Do: when an XPASS test includes a system header, either wait for the PR's macos-arm64 job or
    keep an `@darwin-arm64` marker with the macOS reason until that job passes.
  - Learned on #351.

- **An `extern template` test needs a definition for every specialization it uses, inline ones
  included.** The first two-unit test for #2394 left out the explicit instantiation definitions of
  an inline function and of a member defined in its class, because the using unit instantiates
  those itself ([temp.inst]/1). GCC 16.2 and Clang 23.1 at `-O0` do not: they emit an external
  reference, and the oracle link failed, which looked like a ycxx bug.
  - Do: give every specialization named by an explicit instantiation declaration a definition in
    some unit ([temp.explicit]/12), and build the oracle-only link before comparing.
  - Do: to show which unit's copy a call reaches, let the peer's template return a different
    value (`tests/own/explicit-instantiation/across-units.run.cpp`). A link that merely succeeds
    proves nothing, since an implicit instantiation would satisfy it as well.
  - Learned on #2394.

- **When two builds of one commit disagree on a reduction, suspect undefined behavior first.** On
  #2100 a pack index `U...[sizeof(T) - 1]` crashed one build of main, while the same member
  alias shape was accepted by another build and `U...[pos_v<T> - 1]` in a partial specialization
  was rejected. `Sema::pattern_names_pack()` read `back()` of an empty pattern stack: the garbage
  chose between crash, acceptance and `'template' is not supported yet`, and looked like three
  root causes.
  - Do: when a verdict changes between builds, or between shapes that should take one path, get
    a backtrace (`gdb -batch -ex run -ex bt --args build/bin/ycxx ...`) before reducing further,
    and look for container accesses that assume a scope is open.
- **`tests/own` peers are compiled without exceptions.** The harness compiles a `PEER:` source
  with `-fno-exceptions`, so a peer cannot `try` or `catch`. On #1780, a peer that caught a
  thrown class by its virtual base came back UNRESOLVED.
  - Do: test a class that ycxx throws and a peer catches in `tests/unit/pipeline/linux_local_unwind`
    (`class_throws*.cpp`). Its peer has exceptions, and the aarch64 Linux suite runs it too.
  - Learned on #1780.

- **Probe a calling convention by declaring a stand-in, not by reading the compiler's output.**
  For #1910 it was not obvious from the psABI alone whether a union of a `long double` and a
  `long long[2]` passes in registers or in memory. Reading GCC's or Clang's emitted code to find
  out is not allowed outside a performance diagnosis.
  - Do: define `extern "C" R f(T)` in one object and declare it in another with a stand-in whose
    class is known: `long double` (memory, ST0), `struct { long a, b; }` (two GPRs, RAX and RDX),
    `struct { long a, b, c; }` (hidden pointer). The stand-in whose call returns the right bytes
    names the class. Run one process per case, since a wrong guess can crash.
  - Do: on AArch64 without a sysroot, link freestanding objects with `ld.lld -static -e _start` and
    run them under `qemu-aarch64`. Move the records without arithmetic, so no soft-float library is
    needed, and write `0.0L` rather than `0`, since ycxx converts an `int` at run time at `-O0`.
  - Learned on #1910.

- **Before relaxing an ABI fence, grep the open branches for what else it refuses.** #1933 let
  bit-fields through the System V classifier while the unmerged #2125 added unnamed bit-fields
  to the same refusal. Had the two edits landed on different lines, the merge would have been
  clean and records with unnamed bit-fields would have taken Clang's class in every mode.
  - Do: `git grep -n <field> origin/<branch> -- src` for the fields a fence tests, on every open
    branch of the same area, and name in the PR how the merge must resolve.
  - Learned on #1933.

- **A header test on one Linux target can reach different system headers on the other.** #2381
  added `tests/own/headers/vector-at-exceptions.run.cpp`, gated on x86-64 Linux before merging.
  On arm64 Linux, `<vector>` reached `<linux/stddef.h>`, whose `__struct_group(..., MEMBERS...)`
  uses a GNU named variadic parameter that the preprocessor rejected, and `main` went red (#2390).
  - Do: a local `tools/test --fast` covers only the host's headers. Before merging a new
    `tests/own/headers` test that pulls in C library headers, wait for the PR's linux-arm64 CI
    job too, or gate the test on the target it was checked on with a `PARITY:` issue.
  - Learned on #2390.

- **Test an unwinding construct with the throw in the same function, not only in a callee.**
  #2184's tests threw only from called functions, so every try block had an `invoke`.
  `pipeline::back` enabled pad lowering only for an `invoke` or `resume`. A `throw` directly in a
  try block (libycxx's `std::make_exception_ptr`) was then refused, and the #2050 header matrix
  did not show it (#2442).
  - Do: for each new unwind edge, test a direct `throw`, a direct `throw;` and a call, each with
    nothing else in the function to unwind.
  - Learned on #2442.

- **Not every `__cpp_*` macro is in the draft's feature-test table.** #2050 was asked to give
  `__cpp_exceptions` "the value the pinned draft gives", but the pinned draft's
  [tab:cpp.predefined.ft] lists only `__cpp_constexpr_exceptions`. `__cpp_exceptions` (like
  `__cpp_rtti`) comes from SD-6, and its value came from the oracles instead.
  - Do: before citing a feature-test macro's value, read the pinned draft source with `curl
    https://raw.githubusercontent.com/cplusplus/draft/<pin>/source/preprocessor.tex` (the pin
    is in tests/draft/PINS; `gh api` cannot reach that repository from a session). If it is not
    there, treat the macro as an extension: an EXTENSIONS row, a compatibility.toml entry and
    the oracles' value.
  - Learned on #2050.

- **Publish predefined capabilities for the selected frontend.** Share target
  layout macros across languages and check each frontend's operations before
  advertising extended arithmetic or lock-free atomics. Exercise hosted and
  freestanding C generator calls and compare the full C++ macro text.
  [#3440](https://github.com/yrashk/ycxx/issues/3440)

- **Relink an aborting exception test with the peer driver before debugging the code.** In
  #2184, `pthread_exit` through a new `catch (...)` aborted in the unwinder, and the frame's LSDA
  looked right. Linking the same ycxx object with GCC's driver against the same libycxx gave
  GCC's answer. A plain cleanup with no `try` aborted the same way in ycxx's link, which is the
  known forced-unwind gap (yrashk/libycxx#174), not the new code.
  - Do: when an exception test aborts, link the ycxx object with `gcc -no-pie obj.o
    -Wl,--start-group build/deps/libycxx/libycxx.a build/deps/libycxx/libycxx-abi.a
    -Wl,--end-group -lgcc_s -lm`. That link keeps symbols for `gdb`. If it passes, the code
    generation is fine and the problem is in ycxx's link or its runtime. Also reduce the test to
    the same shape without the new feature.
  - Learned on #2184.

- **A by-value exception handler needs its own object.** An integer catch receives the address
  of the exception object from the runtime, while an ordinary pointer catch receives the
  adjusted pointer value. Copy the integer or the pointer into separate local storage.
  Reassign the parameter and rethrow in the regression so the outer handler must see the
  original exception. Use each handler's type descriptor even in a unit that only catches.
  - Learned on #2665.

- **A rule from an older standard can outlive its revision.** ycxx rejected a compare-exchange
  whose failure order was stronger than its success order, the C++11 rule that P0418R2 removed
  in C++17. libycxx's mutex uses that form, so four headers stopped on it (#1293).
  - Do: when a check rejects library code that GCC and Clang both accept silently, read the
    current wording of the clause before treating the library as wrong, and cite the clause in
    the check's comment.
  - Learned on #1293.

- **A target's record layout needs no sysroot: read constants from Clang's assembly.** For #307,
  unnamed bit-fields lay out differently on aarch64-linux-gnu (their types align the record)
  than on x86-64 Linux and arm64 Darwin, and no GCC cross compiler was at hand.
  - Do: write `extern const int s = sizeof(T), a = alignof(T), o = __builtin_offsetof(T, m);`
    without headers and run `clang++ --target=<triple> -S -o -` for each triple; the `.word` or
    `.long` after each label is the answer. Do the same with GCC for the host.
  - Do: probe a by-value parameter of the record in the same file. GCC and Clang classified
    `struct { float f; int : 32; }` differently on x86-64 (INTEGER and SSE), which a layout
    probe alone would not have shown.
  - Learned on #307.

- **A module rejection test needs its import providers first.** In the pinned self-import
  example, an absent primary interface causes the compiler to stop before it checks the explicit
  import. The interface dependency cycle also needs a graph-level verdict because every ordering
  leaves at least one provider unavailable.
  - Do: compile the primary interface, check the exact self-import diagnostic, and verify that
    removing the explicit import lets the implementation compile. Compare dependency scans when
    the example has no valid compilation order.
  - Learned on #2372.

- **A namespace concept has template name linkage.** Use the namespace's linkage for its concept
  even though no function or object symbol is emitted. Check both an ordinary concept exported
  from a global-fragment header and an unnamed-namespace concept in the same header. Learned on #3023.

- **Keep the first TLS probes independent of the thread library.** The compiler can link
  some foreign ELF TLS objects while still rejecting C++ `thread_local` declarations.
  A test that includes `<thread>` or `<pthread.h>` can fail on unrelated header syntax
  before it reaches a TLS declaration. Start with separate namespace, block, static-member,
  and extern cases. Check a thread-creation control before adding a per-thread runtime probe.
  Learned on #2299.

- **A native unwind scenario's caller needs unwind information too.** On #2162, a constructor's
  landing pads were right, yet its scenario terminated: the `extern "C"` function that called the
  constructor had nothing to destroy, so it had no landing pad, and x86-64 Linux writes no FDE
  for such a frame (#1931). The unwinder stopped there.
  - Do: when a native scenario terminates, list the FDEs (`readelf --debug-dump=frames`) of every
    ycxx frame between the thrower and the catcher. Give each scenario function an object to
    destroy until #1931 lands.
  - Learned on #2162.

- **Test explicit instantiation across a translation-unit boundary.** A call in the same unit
  can instantiate the function implicitly and hide a missing explicit definition. Build a peer
  with just the declarations and link it against the unit that supplies the definition. For
  `extern template`, use a consumer that sees an incomplete type and a provider that completes
  it, so a consumer that instantiates the body fails. Learned on #2305.

- **Distinguish a draft example's library prerequisite from the language it exercises.** The
  sorting lambda in [expr.prim.lambda.general]/1 waits for `<cmath>` (#349). An arithmetic
  magnitude comparator exercises the same lambda and `std::sort` call. Mixed-sign input whose
  numeric and magnitude order differ checks that the algorithm uses the closure.
  - Learned on #2391.

- **A peer's optimizer can remove what an unwind test observes.** On #1932, the native
  `allocated` scenario passed with ycxx's object and with GCC's at `-O0`, and failed with GCC's at
  `-O1`: GCC removed the `new`/`delete` pair of an object that did not escape, so the counting
  sized `operator delete` never ran ([expr.new]/14 allows that).
  - Do: in a native scenario that counts allocation or deallocation calls, pass the pointer to an
    external function (`keep(p)`) so it escapes, and run the peer's own build at `-O0` and `-O2`.
  - Learned on #1932.

- **`has_written_noexcept` is true for `noexcept(false)`.** On #1932, a class whose destructor was
  written `noexcept(false)` had its functions refused, because `pipeline::front` left out every
  function with a written exception specification from the landing-pad set. Only a non-throwing
  one ([except.spec]) needs no pads, and irgen already asks `noexcept_function()` for that.
  - Do: decide on the evaluated exception specification, not on whether one was written.
  - Learned on #1932.

- **New landing pads reach freestanding tests.** When #1932 gave a guarded static's initializer
  a pad, the freestanding static links of `unit.linux_exit_runtime` and `unit.aarch64_linux`
  failed on an undefined `_Unwind_Resume`: no unwinder is linked there.
  - Do: build freestanding fixtures with `-fno-exceptions`, as GCC's freestanding code does, and
    keep the hosted build of the same source with exceptions.
  - Learned on #1932.

- **A by-value catch parameter is initialized before its handler becomes active.**
  `__cxa_get_exception_ptr` supplies the adjusted address to copy from, and `__cxa_begin_catch`
  activates the exception and decrements the uncaught count. A base-class handler supplies a
  mandatory copy witness even when an exact-class handler could elide the copy.
  - Do: check the uncaught count in the copy and in the body separately. Check the order of
    body-local, parameter, and exception-object destruction after the handler exits. Keep the
    scalar-handler rejection checks in sync when the diagnostic names the supported forms.
  - Learned on #2555.

- **Anonymous union names need the same backing object.** An unqualified block name and a
  qualified namespace name each designate a member of the unnamed union object. Giving variant
  names separate storage would make an ordinary assignment and read pass, while breaking their
  required address identity.
  - Do: compare the addresses of two differently typed variants and verify that an inner union
    shadows the outer name while using its own storage.
  - Learned on #1755.

- **Put a leading member in an alignment harness.** A buffer at offset zero satisfies every
  offset check. Test a request above and below the element type’s natural alignment, and
  check the buffer’s size and offset as well as the enclosing type’s alignment. Verify that
  removing the stronger request fails the test. Learned on #2229.

- **Distinguish expansion statements from an ordinary range loop.** A single-type sum can
  succeed after ordinary loop lowering. Use a heterogeneous list with `if constexpr`, a
  constexpr iterating binding used as a template argument, or distinct static locals in
  the expanded bodies. Record each form's oracle result independently. Learned on #2314.

- **Remove cached oracle verdicts when adding a reviewed draft case.** macOS regeneration reruns
  the automatic fragments and leaves reviewed cases to the driver. #2218 caught old rows that
  ordinary regeneration had left behind. Both modes now keep the same set of eligible examples.

- **Linkage examples need observable references to the declared entities.** In [basic.link],
  syntax alone cannot show whether the block-scope `extern` names select the internal-linkage
  function and object or the function declared with C language linkage.
  - Do: call the functions and give the shadowing variables different values. Removing the
    nested `extern` declaration must make the linked test fail.
  - Learned on #2376.

- **Compile the phase the example actually describes.** The draft's macro-concatenation example
  gives both an input and its expansion. Joining them into one syntax test redefined an array.
  Check the expansion as preprocessing tokens, compile independent alternative code blocks
  separately, and keep one result for the whole draft example.

- **Draft expectations can drift from the compiler's coverage.** An expected-failure row can
  hide a newly passing case from the dashboard, and an unexpected failure can leave the published
  pass count unchanged. Join every draft test to a result from the same CI revision and target,
  and count `PASS` and `XPASS` from the report. Display the measured revision beside the score.

- **A test checkout and its compiler binary can have different revisions.** Switching to a merge
  commit leaves the candidate executable on disk. The test driver records the checkout revision
  and the compiler's version separately. A warm build can replace the binary at the same path.
  A report from a run that builds and tests must capture the compiler version after the build.
  - Do: rebuild the compiler at the measured revision and compare its reported revision against
    the checkout revision in each shard and feature measurement. Matching verdicts can also come
    from a stale binary, including when feature measurements supply the draft coverage fallback.
  - Learned on #2486, #2524, and #2664.

- **An example can name the diagnostic line in another comment.** In [basic.scope.class]/1,
  `error at #1` appears on the line that instantiates a template, and `#1` labels the declaration
  that must be diagnosed. All three compilers reported the declaration line, while the generated
  test expected the instantiation line.
  - Do: resolve the numbered target before comparing oracle locations, and emit a relative
    marker so added headers and test metadata do not move the expectation.
  - Learned on #1804.

- **An immediate invocation can fail while evaluating one of its arguments.** The entry
  thunk's debug locations start at the expression. Match its failing direct call to a
  written subexpression by location and callee, and keep the enclosing immediate call as
  context for the constant-expression requirement.
  - Learned on #3616.

- **Constant evaluation of a closure involves its provider and its captured state.**
  The draft's nested-lambda example initially failed in the assertion header and in calls
  through stateless non-constexpr provider objects, before the intended mutable-state read.
  - Do: use constexpr stateless providers when isolating the captured-state check. Verify
    that making the captured closure constexpr removes its diagnosis, and retain a native
    case to exercise calls through runtime state.
  - Learned on #2333.

- **Track earlier constructor bodies read by a delegation-cycle check.** An out-of-class
  definition can close a cycle that crosses incremental groups. Follow the resolved constructor
  identities and read the earlier bodies through the program's existing queries. Edit an earlier
  delegation edge to check that the later diagnostic is updated. Learned on #1751.

- **Ignorable attributes require a negative control.** An initialized local and a parameter
  still produce the expected result when a compiler discards `[[indeterminate]]`. GCC diagnoses
  use on a variable with static storage as an attribute warning, while Clang 23 recognizes
  neither the placement constraint nor the attribute.
  - Do: pair valid uses with isolated argument, storage and redeclaration diagnostics. Promote
    GCC's diagnostic in the storage fixture only after verifying it recognizes the attribute.
  - Learned on #2317.

- **Floating literals use different reporting paths in code and preprocessor expressions.**
  Check the literal type and span in both. An ordinary warning appears after the interactive
  terminal closes. Under `-Werror`, the standalone preprocessor and a translation unit select
  different trace events. Open enough terminal rows to inspect every reported operand.
  - Learned on #3263.

- **A container of a new element type first needs `new` and `delete` of that type.** On #329,
  `std::vector<double> v{1.5, 2.5}` still failed after the initializer-list constructor phase
  worked. The error was `'new' is not supported yet` in `memory_base.hpp`'s `construct_at`
  concept, because `new` allowed only integral and pointer types. `std::vector<int>` had hidden
  that gap.
  - Do: before you chase a library error for a new element type `T`, compile
    `::new (p) T(x)`, `delete new T(x)` and `new T[n]` on their own.
  - Learned on #329.

- **A user-generated static assertion can fail before rendering the message.** The location
  of an unsupported message expression differs from the assertion diagnostic. Matching only
  an exit code counts both as the same result.
  - Do: put the assertion and message expression on separate lines and verify the error
    locations. Compare the rendered diagnostic before and after shifting the data pointer or
    changing the reported length.
  - Learned on #2326.

- **A local oracle run can pass by skipping the oracle.** On #2135, two new reject tests passed
  locally and failed CI's oracle job. A container restart had removed Clang 23 (apt-installed
  `clang-23` does not survive one), and `tools/test` skips a missing compiler unless told not to.
  GCC 16.2 was found, but a probe that compared only exit codes missed its extra errors: it
  reports why a special member is deleted on the variant member and the class head. Every error
  must sit on a `//!` marker.
  - Do: before every push, run CI's check on the tests you touched:
    `tools/test --cxx gcc --require-oracles <own/... paths>`, and the same with `--cxx clang`.
    After a container restart, check that both report "(under test)".
  - Do: give an oracle's extra error lines `//! error[gcc]` or `//! error[clang]`, which apply
    to that compiler only.
  - Learned on #2135 and #2155.

- **Variadic friendship needs an access check after the expansion.** A compiler can parse
  a friend pack without granting access to its elements, and a wrong rejection can occur
  while parsing the friend declaration.
  - Do: observe private state from multiple expanded friends, including packs of different
    sizes. Check an unlisted specialization's diagnostic at the private access and verify that
    adding it to the pack makes the program compile.
  - Learned on #2319.

- **Return-reference lifetime checks start at the initialized result.** A static lvalue
  can create a temporary during reference binding. A call returning a reference can also
  contain a temporary argument while its result still refers to a retained object.
  - Do: trace the existing lifetime-preserving expression paths after return conversion.
    Include both a converted lvalue rejection and a call with a temporary argument that
    returns a stable reference.
  - Learned on #2334.

- **A new check that rejects valid code may be reporting a wrong binding.** On #2352, the
  returned-reference check rejected `S s; return s;` through `operator const int&()`, which GCC
  and Clang accept. The check read the tree correctly: ycxx copied the conversion function's
  result into a temporary and bound the reference to that, so `main` returned a dangling
  reference ([dcl.init.ref]/5.1.2 binds to the function's result directly).
  - Do: when a new diagnostic fires on code both oracles accept, compare at run time the address
    the old build binds with the oracles' before exempting the path from the check.
  - Learned on #2352.

- **A call that works with one candidate can fail with two.** On #2129, `push(std::string&&)`
  alone accepted `push("hello")`, and so did `push(const std::string&)` alone. With both
  declared, the call reported "no matching function". A single candidate goes straight to
  initialization. An overload set first ranks implicit conversion sequences, and `constructor_ics`
  answered "unmodelled" for every class template specialization. That made both candidates
  silently not viable.
  - Do: when an overloaded call fails, try each candidate alone and then a non-template class of
    the same shape. A difference points at the ranking (`Sema::ics`), not the conversion.
  - Learned on #2129.

- **A constant test that ends an object's lifetime needs an object nothing ends again.** On #765,
  the first `std::destroy_at` constant tests destroyed a local `int`. GCC 16.2 and Clang 23 both
  rejected them ("destroying 'i' outside its lifetime"), because the scope's implicit destruction
  ends the object a second time ([basic.life]/9), even for a scalar. ycxx accepted them. Rebuilding
  the object with `std::construct_at`, or using `new` and `delete`, ran into separate gaps in ycxx
  and in Clang.
  - Do: in a constant test, destroy a subobject of an object with a trivial destructor (a member
    or an array element), and run the oracles before writing the ycxx side.
  - Learned on #765.

- **Measure inherited construction through both subobjects.** Check that the call argument
  is evaluated before base construction and that the derived member is initialized afterward.
  A public constructor using-declaration does not grant access to a protected base constructor.
  - Learned on #2292.

- **A run test checks only the order the draft guarantees.** #368's
  `own/dynamic-init/inline-variables.run.cpp` expected inline variables to initialize in declaration
  order with the unit's other variables. GCC and ycxx do that, so the test passed locally. CI's
  Clang oracle failed it: Clang runs inline variables before the unit's ordered ones, which
  [basic.start.dynamic]/1 allows, since it leaves a partially-ordered variable unordered with an
  ordered one defined before it.
  - Do: before writing an initialization-order test, list which pairs the draft orders. Assert
    only those pairs. If a ycxx choice beyond them matters, check it in a unit fixture.
  - Do: run the new own tests with `--cxx clang` and `--cxx gcc` before pushing, as the #86 lesson
    says.

- **Keep libycxx's namespace attributes in a header reduction.** Nine headers stopped at
  `ratio.hpp:120` (`'class' is not supported yet`), and standalone reductions of the struct, the
  parameter and the producer all compiled. The cause was the enclosing
  `namespace [[__gnu__::__visibility__(...)]] __ycxx`: several native ABI fences
  (`plain_class_template_type`, `in_attributed_namespace`) refuse anything declared under an
  attributed namespace.
  - Do: reduce from the preprocessed header (`-E`) and keep the attributed `namespace` blocks
    until the reduction still fails without them. Write a reduction by hand only after that.
  - Do: put a fence that only concerns native symbols in native output (`unit_of`, `back.cppm`),
    not in sema, so `-fsyntax-only` and constant-only uses are not refused.
  - Learned on #468 (`<ratio>`).

- **A green local gate can skip a whole kind: read the UNSUPPORTED reasons.** Until #646,
  `tests/features/ycxx.txt` gave `run` to arm64 hosts only, so on x86-64 Linux, where most
  sessions work, `tools/test --fast` passed with about 1,200 run tests UNSUPPORTED. #1697's
  refresh broke a run-time path (libycxx's `<iostream>`, `__gmin`) that only macOS/arm64 CI
  executed, and the fix cost a CI cycle.
  - Do: read the summary's UNSUPPORTED reasons before trusting a green gate. A count in the
    hundreds, or a reason naming `tests/features/ycxx.txt`, means a kind of test did not run.
  - Do: give a host a feature as soon as its suite can pass with expected failures. On #646, 25
    host-qualified XFAIL rows, each naming its issue, made `run` hold on x86-64 Linux, and the
    core stage went from 35 s to 63 s on four cores.

- **Keep the draft's header blocks as headers in an ordered test.** Generate a companion from
  the pinned block and point its include sites at that file. Give unrelated examples distinct
  companion names when the prose uses the same header name. Then check the provider and the
  importer through the driver's ordered-unit path.
  - Learned on #2379.

- **A new target turns an OS gate into a machine gate.** On #1991, eight tests marked
  `REQUIRES: linux` were about x86-64 Linux (x87 `long double`, the host's x86-64 glibc headers).
  On linux-arm64 they failed, and two preprocessing tests were UNRESOLVED, since Clang could not
  preprocess them either, which no expected failure covers.
  - Do: when a test states one machine's facts, require that host (`REQUIRES: linux-x86_64`).
    When a target joins, run its suite before enabling `run` and read every difference with the
    nearest existing target: on #1991 only two of 21 failures were the new back end's own.
  - Do: measure the new target from any host first: `tools/test --target TRIPLE --sysroot DIR
    --emulator 'qemu-aarch64 -L DIR'` ran the whole core stage in a minute on four cores.
- **Check whether a fragment's diagnostic is optional before adding a harness.** The pinned
  [temp.res.general]/6 example deliberately leaves the invalid templates uninstantiated.
  Record the draft's reason for skipping the example so a compiler's early syntax diagnostic
  does not become a required conformance verdict. Learned on #2405.

- **Read `DT_NEEDED` before you conclude a library made no difference.** #2084's reproducer
  linked with `-lc` and still hit glibc 2.39's `_dl_fini` assertion, so the issue blamed the
  loader for every libc-free program. Ubuntu's GCC links `--as-needed` by default, and `-lc` never
  reached the program. With `-Wl,--no-as-needed -lc` the program ran correctly. That pointed at
  the cause: with no object depending on libc, the loader left itself out of the object list
  (`r_debug`), which made a cure possible without skipping any checks.
  - Do: `readelf -d` every probe binary whose link flags are part of the experiment.
  - Do: to compare loader state black-box, break at the loader's finalizer in `gdb`
    (`break *$rdx` at the program's entry) and walk `r_debug` from `DT_DEBUG`.
- **A closure capture and its receiver can fail for different constant-evaluation reasons.**
  The pinned [expr.const.core]/2 example calls through namespace-scope lambda objects whose
  values are not constant (#2140). A separate case with constexpr factories still exercises
  copying and invoking the closures created during evaluation. Learned on #2404.

- **Run the real program that a constant-evaluation issue blocks, not only its reduction.** The
  playground calculator's compile-time run (#1990) stopped at #1870 first. Once that was fixed,
  it stopped again at a trivial copy of a result whose `int values[N]` member was never
  initialized. GCC accepts that copy, but Clang and the draft reject it. The second wall was a
  one-line change to the sample (`= {}`), not to the compiler. Reductions alone would not have
  shown it.
  - Do: after the fix, append the blocked `static_assert` to a scratch copy of the whole program.
    Check that copy with ycxx, GCC and Clang before you write the fix's summary.
  - Learned on #1870.

- **When a test is many times slower on one OS, profile one process launch before tuning
  the schedule.** Hosted macOS ran `daemon.compatibility` in 1,500 s, against 126 s on Linux.
  Two scheduling studies (#1230, #1525) moved its start without changing that runtime. The cause
  turned out to be a fixed tax on every launch. The Mach-O `ycxx` exported about 41k weak C++
  definitions, and dyld resolved each one by name at launch, about 135 ms per process. The test
  launches ycxx 5,438 times.
  - Do: time a trivial invocation (`ycxx --version`) on both hosts. Count the launches by
    wrapping `subprocess.run`. On macOS, profile the launch (`xcrun xctrace record --template
    'Time Profiler' --launch -- <exe>`) and count weak binds
    (`dyld_info -fixups <exe> | grep -c weak-def-coalesce`).
  - Do: a freshly linked program's first launch on macOS also waits on the system's assessment of
    it (about 3 s locally, then about 12 ms). Expect that cost per new executable a test runs.
  - Learned on #1729.

- **Check libycxx's headers for a cross Linux target through a symlinked include path.** ycxx
  searches `/usr/include` only for its native target, so `--target=aarch64-unknown-linux-gnu` on
  an x86-64 host finds no C library, and libycxx's `#include_next <math.h>` fails. An `-isystem`
  of the cross C library comes before libycxx's own directories, where `#include_next` never
  looks, and an `-isystem` naming a system directory is searched at the system directory's
  place, so passing libycxx's directory again changes nothing.
  - Do: link libycxx's `include` and generated `include` directories and ycxx's
    `resources/linux/include` under new names (`ln -s`), and pass those, then the cross C library
    (Debian's `/usr/aarch64-linux-gnu/include`), with `-isystem` in that order. Without the
    resource directory, libycxx's `<stddef.h>` never reaches the one that declares `max_align_t`,
    and every header stops at `cstddef.hpp` (#2004). Compare the errors with x86-64 Linux's for
    the same file.
  - Learned on #1997 and #2004.

- **Map a header chain past its first wall with an overlay, and check both gates.** Every
  header on `<iostream>`'s path stopped at one line of `move.hpp`, which showed nothing behind it.
  - Do: copy only the blocking libycxx file into a scratch directory, stub the construct there,
    and put that directory first with `-isystem`. A copy of the whole include tree breaks
    `#include_next`.
  - Do: run `-c` as well as `-fsyntax-only`. The mangler runs only for objects, so the first
    `-c` error (#773) never showed in a syntax sweep.
  - Do: reduce each wall to a header-free example and check it with Clang and GCC before filing.
    Clang and GCC disagreed on the mangling there (#777), which made it a decision, not a fix.
  - Learned on #776.

- **A dependent member type shares its qualifier's nested-name delimiters.** Mangling
  `typename detail::Identity<T>::type` encoded the class qualifier as a complete type and
  added a second `N ... E` pair around it. Emit the class qualifier as a prefix and check both
  the resulting symbol and substitutions used by later parameters.
  - Learned on #3353.

- **A measured feature map already records the applicable draft cases.** On #2330 the
  site could show a measured inventory while the draft page waited for its own archive.
  - Do: reuse the validated same-revision cases for draft outcomes and report generated
    tests outside their measured plan. Use the complete archive when its revision matches.
  - Learned on #2330.

- **Authenticate a test archive before decoding it.** The #3426 cache review found that
  a checksum after tar extraction let unverified bytes reach decompression. Bound and
  verify the compressed input first. On a cache hit, match the allowlisted member inventory
  before opening cached files. A valid archive can still select a different cache entry
  when the pinned member inventory changes.

- **Build your own baseline: another worktree's `build/bin/ycxx` may predate its checkout.**
  #1721 took the `<iostream>` baseline from a sibling worktree whose HEAD was the same `main`
  commit, but whose binary was built 12 hours earlier, before several merges. Its 251 errors were
  really 419 at that commit, and a `less<>` ambiguity it lacked looked like a regression of the
  fix. An hour went to reducing and debugging it before the binary's mtime showed the cause.
  - Do: measure the baseline with a binary you built from the base yourself. Commit or copy the
    fix aside, restore the touched file, rebuild incrementally, copy `build/bin/ycxx` to the
    scratchpad, and restore. Compare against `git log -1 --format=%cd` before trusting any other
    binary.
  - Do: debug with `ycxx cxx --no-daemon`. Through the daemon, the compiler's own stderr
    (temporary prints) never reaches your terminal.
  - Learned on #1721.

- **A reflection test must see the declaration that evaluation produces.** A successful
  `define_aggregate` call can hide wrong member order or dropped layout options unless a
  later declaration uses the synthesized class.
  - Do: initialize generated members positionally, check named member values and query layout
    when the member descriptions supply alignment or bit widths. For invalid descriptions,
    correct only the invalid input to confirm the diagnostic belongs to that constraint.
  - Learned on #2322.

- **A `PEER:` test runs under every oracle, and the peer is always Clang's.** #1778's
  `own/abi/dependent-operator-args.run.cpp` passed with ycxx and Clang. Under `tools/test --cxx gcc`
  the GCC-built test linked against the Clang-built peer, and the `decltype(X)` default (`DT` in
  Clang, `Dt` in GCC) left six symbols undefined. Main's oracles job was red for every PR until
  the follow-up.
  - Do: put only forms Clang and GCC mangle alike in a peer test, and check that with
    `diff <(nm clang.o) <(nm gcc.o)` on the test's own object. Test a mode-dependent symbol per
    `-fcompat` mode in `tests/daemon/compatibility.py`, with that mode's own peer compiler.
  - Do: run `tools/test --cxx gcc core own/abi` and `--cxx clang` before pushing a new peer test.
    `tools/test --fast` runs only ycxx.
  - Learned on #1748.

- **A failed CI check blocks a merge, whatever the local gate says.** #1778 merged on the
  merger's local gate (`tools/test policy build failed affected core`), which runs neither the
  GCC/Clang oracle suites nor the feature-map check, while its own CI showed both oracles jobs
  failing. Main's oracles job then failed for every PR. The merge script now refuses such a PR.

- **Check that a test's library header compiles before writing tests around it.** On #295 the
  first eight `<=>` tests included `<compare>`. On main that header stopped at unrelated
  `<type_traits>` gaps, so every test failed for reasons the feature could not fix, and the tests
  were rewritten.
  - Do: compile `#include <header>` alone with ycxx first. If it fails, give the tests a small
    stand-in header under `inputs/` that declares what the feature needs, as the draft specifies
    it. Keep one XFAIL test on the real header, citing the blocking issues.
  - Learned on #295.
- **A feature probe must use nothing but the feature.** On #282, 40 of the first 150 probes failed
  on something else: `auto` to hold a lambda, a nested `struct`, a default argument, `alignas`.
  Each would have filed the wrong status and the wrong failing example.
  - Do: write a probe from features already known to work, and confirm each failure with a
    one-line micro-probe of the feature alone before recording it. ycxx's first error names the
    construct it stopped at, which shows at once whether that is the feature under test.
  - The same pass found that a coverage check walking up to cited ancestors could not fail
    (`[class]` covered every `[class.*]`): mutate the data (rename a cited clause) to see the
    check fail (DECISIONS §5.6).
  - Learned on #282.

- **Start the spec-only test author at the slice's first commit, briefed on every step.** On #336
  the author wrote 84 tests from the draft while the back end was being written, checked against
  both oracles. Run against ycxx they found two front-end bugs no hand probe had (arithmetic
  between an enumeration and a floating type accepted; `static_cast<E>(-2.9)` not constant), a
  lexer error the draft's own example contradicts (an overflowing literal is an infinity), and
  that `<math.h>` is libycxx's wrapper of `<cmath>`, so no `<math.h>` test can pass until #349.
  - Do: launch the author in its own worktree before writing the back end; cherry-pick its commit
    and triage each failure as a bug, a missing feature (XFAIL with the issue) or a test that leans
    on an unrelated gap (move that line into a function).
  - Learned on #336.
- **Test a long-lived connection's lifetime before the review.** Both P0s of #99 were in the
  LSP tunnel, and the functional tests could not have shown either:
  - a one-thread copy loop deadlocked once a large answer and a large edit crossed;
  - an open session kept the daemon from ever shutting down.
  The review's probes found both in minutes.
  - Do: for any connection that outlives a request (a tunnel, a watch, a subscription), write
    two tests first. One sends messages larger than the socket buffers both ways at once. The
    other stops the server while the connection is open and checks that both ends exit.
  - Learned on #99.

- **Build twice in one session before calling a stage incremental.** On #63 the first warm
  rebuild crashed in sema: `Entities` assumed it allocated every entity handle, and the back end
  had interned string literal entities in between. Nothing per-process had shown it.
  - Do: test a cell graph with a session that builds, edits and builds again, and compare with a
    cold build. Insert a declaration first too: the warm session then numbers entities
    differently, which catches output ordered by handle.
  - Learned on #63.

- **Exercise reuse through the real driver, with several translation units.** In each of #85's
  three parts, the one review found an unsound reuse that `unit.pp` missed:
  - a main file and a header shared a region;
  - the include depth was not part of a region's value;
  - an include guard's empty region dropped directives outside the group.
  All three showed with `ycxx cxx -E a.cpp b.cpp`, whose TUs share one session. The unit test's
  edit sequences varied the files, but not the roots, the depths or what lay outside a guard.
  - Do: for a cache keyed by something less than all the inputs, list what the value also depends
    on (root or not, depth, text outside a summarized part). Then write one multi-TU repro per
    item, through the driver, before the review.
  - Learned on #85.
- **A spec-only test author keeps the oracles honest.** Asked for "a skipped group may hold an
  unmatched `'`", #85's test author found that [lex.pptoken]/2 makes it ill-formed. GCC agrees,
  and Clang, which ycxx had copied, does not.
  - Do: brief the author with the clauses, not with the expected behaviour, and treat an
    oracle-versus-draft disagreement it reports as a decision to make, not a test to drop.
  - Learned on #85.
- **An incremental-equals-cold check also catches values that depend on the session.** On #85,
  `unit.pp` compared a warm session's `Region` with a fresh one's after each edit. Five states
  differed, while every token, location and name matched. The difference was `Region::files`,
  which held `FileId`s numbered in the order a session first saw each path.
  - Do: compare whole values, not what they print. Keep handles that a session numbers out of
    values; use paths or fingerprints.
  - Learned on #85.

- **Rerun the crash survey after every change, through the real driver.** On #41 a survey of
  every draft example found no crash; two later changes (placeholder records with an uninterned
  type, then the switch to #33's checked `array_of`) brought crashes that the earlier survey
  could not see, and test flags (`-freflection`) brought exit 2s that only the driver passes.
  - Do: keep the survey a loop over `tools/test core` plus a direct run, and rerun it last.
  - Do: an expected-failure list must never cover a crash (`Crashed` in tests/driver/kinds.py).
  - Learned on #41.

- **Keep member-query results within the constant evaluation.** Reflection member queries return
  a vector. Use it as a local in a consteval function, then return the result of the checks.
  For a test of static materialization, verify that the resulting storage is readable at runtime.
  - Learned on #2288.

- **A default-constructed handle is a real handle.** `QualType{}` is type number 0, the first type
  interned (often `int`). The interpreter used it as "no pointee" for `std::nullptr_t`, and so
  skipped its `void*` cast check for every `int*`. The unit tests' world happened to intern `int`
  first, which is how it showed.
  The same happened three times on #88: `EntityId{}` in a new `TemplateArg::templ` field made every
  dependent template argument name entity 0 (the first class template declared), `ConstId{}` did
  the same in step 6, and an empty `SeqId<TemplateParamSema>` crashed until list 0 was interned as
  the empty one.
  - Do: say "none" with a flag or `std::optional`, or with the kind's `none` enumerator where the
    handle has one (`ConstId::none`, `NodeId::none`), never with `T{}`. Give a new handle field
    `= X::none` (or intern the empty list as index 0), and test with the argument declared first.
  - Rule: AGENTS.md, "While working".
  - Learned on #25 and #88 steps 6 and 8.
- **The global namespace is `EntityId::none`.** On #1549 a fallback owner bailed out when its
  scope was `EntityId::none`, meaning "no scope". That guard silently dropped every case at global
  namespace scope, which was most of the tests.
  - Do: before treating `EntityId::none` as "nothing there", check whether the place can mean the
    global namespace (an enclosing namespace, a scope, a lookup context). Test at global scope and
    inside a named namespace.
- **Qualified lookup follows directives throughout the inline namespace set.** The visible-name
  index can answer a direct search without visiting each inline child. If that search finds
  nothing, the directive fallback must still visit the children, including nested inline
  namespaces. Check qualified class and function templates and a direct declaration that hides
  the nominated namespace's declaration.
  - Learned on #2373.
- **Test blocked storage past its first block.** #107's chunked pools passed a concurrency test
  that never left block 0; the review found that any list longer than the next block aborted,
  which one 3,000-statement function triggers.
  - Do: test such storage at the block edges, with a range longer than a block, and at a scale
    where every column crosses several blocks.
  - Learned on #107.
- **A reference into a growing side table dangles.** A `const TypeRec&` held across creating
  another type pointed into a reallocated `std::vector`, giving a wrong diagnostic that depended
  on the file's length. Use a `std::deque` for tables whose records are referenced, or return
  records by value.
  - Learned on #41.

- **A check over a build that reuses everything checks nothing about work.** On #274 the JSON
  memory checks ran on a build after an unchanged rebuild. Every event was `reused` and every sum
  was 0 = 0, so dropping the per-kind sums went unnoticed until the mutation run.
  - Do: run checks about what work did (sums, allocations, executions) on a build that re-runs
    something, and assert the total is non-zero.
  - Learned on #274.
- **A persisted optimization selector must survive a new engine.** The current L2 unit key can
  contain direct-symbol operands numbered by its process. Use reference-free units for exact
  tuning profiles. Exercise the same rule on cold and resident compiles and replace the file
  at the same path to check that request identity follows its contents.
  A rule shared by multiple backends needs a target-aware decision key and a separate status
  for rule eligibility. Test an inactive rule next to an applied rule in the same profile.
  - Learned on #3060.

- **The compiler result can precede the engine summary in JSON.** A cold compile and a daemon
  request delivered the same missing-semicolon report in different positions in the trace stream.
  - Do: identify the compiler result by its `exit_status` field, and check the diagnostic
    independently in the executing and reused query events.
  - Learned on #2593.
- **Editor aliases can have different unsaved contents.** Before offering an edit, compare the
  target buffer with the source snapshot that supplied the range. Attach the edit to that
  document's version. Test divergent open aliases and confirm that matching buffers receive
  the action again. Learned on #2221.

- **Fuzz incremental == cold on every derived output, diagnostics included.** The engine's
  values, dependency lists and executions matched cold runs from the start, but `diags_of` was
  wrong in 119 of 300 edits: pruning by `has_diags` missed a backdated cell whose subgraph gained
  diagnostics, and a backdated cell whose dependency list changed. The design had argued the
  pruning in prose. A mutation check (drop one recorded dependency) confirmed the fuzz bites.
  - Do: compare every output kind against a fresh `Db`, and check "nothing executes" for every
    cell the cold run executed. Mutate the engine once to see the check fail.
  - The review then found what the fuzz missed: a cell validated green kept a stale durability,
    because durability is a derived field outside the fingerprint, so the shortcut served a wrong
    value. Any cached field that is not in the fingerprint needs its own update rule and test.
  - Learned on #14.

- **Change the source standard without editing the source bytes.** Reuse the resident input
  slot, compare its diagnostics and cache selection, then restore the original standard.
  Check new fingerprint tags and serialized byte positions independently. WASI added a flag
  byte even though its single-threaded targets share the fingerprint for both flag settings.
  Learned on #3417.

- **A `std::tuple` over a long type list is a compile-time trap with GCC 16.** The AST spike stored
  240 node kinds as `std::tuple<std::vector<Ts>...>`; `std::get` on it cost over 50 s of front-end
  time, while the reflection-derived code for all 240 kinds took about 2 s.
  - Do: index per-kind storage by a kind number (an array of untyped pools), and measure
    `-ftime-report` before blaming reflection.
  - Learned on #2's spike.

- **Check generated code against C, not against expectations you wrote.** The back end's first
  plan widened every narrow argument to 32 bits in `lower`. Apple arm64 does that only for
  register arguments; on the stack a `char` keeps one byte. That came out of rereading Apple's ABI
  notes, not out of a test, and the plan's own golden tests would have agreed with the mistake.
  - Do: link generated functions with a C harness compiled by the bootstrap compiler. The harness
    computes the expected value with the same C expression and calls across the ABI both ways, with
    more than 8 arguments and narrow types. One harness covered about 60 functions and thousands
    of value pairs.
  - Do: mutate the back end once (swap a pattern's form, flip a calling-convention flag) and see
    the harness fail.
  - Learned on #26/#28.
- **Test a selection's invariant end to end, not just its helper.** The test driver's shard
  helper was unit-tested and correct, but main.py fed each stage a list that depended on earlier
  shards' picks, so shards skipped some tests and doubled others: CI could go green without
  running them. A review found it; a self-test running `tools/test --list --shard i/N` for every
  i and checking the union equals the unsharded list now guards it.
  - Do: for partitioning, ordering or filtering code, check the invariant (every item once,
    nothing lost) through the real entry point, with state that makes the stages interact.
  - Learned on #5.
- **CTest fixtures can also be discovered by `tools/test`.** The affected stage recognized
  `.accept.cpp`, `.reject.cpp` and `.run.cpp` under `tests/unit/` and ran Linux fixtures with the
  default Darwin target, after their Linux CTest passed.
  - Do: give CTest-only C++ fixtures plain `.cpp` names and check discovery before the full gate.

- **Shared JSON readers can have different duplicate-member policies.** Preserve the wire
  parser's behavior when extracting it from the language server. Validate configuration
  documents through the strict entry point and test both against the same upstream fixtures.
  Keep deliberate malformed byte sequences in the repository's binary test input layout.
  - Learned on #3054.
  - Learned on #196.

- **A harness check must be able to fail: mutate where the data actually flows.** On #19, a
  mutation dropping the engine's file-input dependencies did not bite, because headers reach the
  pipeline through pp's session and the daemon's file table. The review then found three checks
  that could not fail: a restarted daemon answers like a cold one, `-E` runs no engine query, and
  the comparison dropped messages.
  - Do: for each check, name the bug it catches and mutate that layer (here the daemon's batch,
    a daemon that dies); compare everything the compiler writes, not a projection of it.
  - Rule: DECISIONS §5.6.
  - Learned on #19.
- **A verifier's tests need malformed inputs, not only round trips.** #23's round-trip tests passed
  every op, and the one review still found two P1s in the verifier: a terminator's results accepted
  on a second path into the normal successor, and an out-of-bounds read on a malformed body. Each
  showed up with a five-line hand-written body.
  - Do: for every rule a verifier enforces, write one body that breaks it and check the error. Do
    the same for every guard the parser relies on.
  - Rule: DECISIONS §5.6.
  - Learned on #23.

- **Let the oracles' output drive bulk-classification rules.** The draft-example extractor's first
  rules for "OK", "error" and "fragment" were guesses. Counting the oracles' error messages and
  the comments on the lines they hit found the real annotation forms ("ambiguous", "access
  error") and fragment signatures in three rounds, and halved the noise in the disagreement table.
  Running the generated suite through `tools/test --cxx clang|gcc` then caught 25 tests whose
  markers the driver did not recognise, which the extractor's own comparison had missed.
  - Do: write the crudest rules, run the oracles, histogram the messages, then refine. Check the
    generated tests through the real driver before committing them.
  - Learned on #6.

- **Run sanitizers on any concurrent code before trusting its results.** The spike's fork-join
  passed its demos while one of them crashed now and then: the joiner freed the join while the
  last finisher was still notifying it. ASan found the bug at once; TSan and repeated fuzzing
  confirmed the fix.
  - Do: build `-fsanitize=address,undefined` and `-fsanitize=thread` variants of concurrent
    code, and run them before quoting any numbers.
  - Learned on #1's spike.

- **Determinism checked only on cold builds proves little.** In a cold build every result is new,
  so the outcome at 1 and N threads is equal by construction.
  - Do: compare thread counts on incremental rebuilds after edits, where early cutoff and reuse
    actually happen.
  - Learned on #1's prototype review.
- **A build script can report PASS for a crash.** In bash, `if run; then` disables `set -e` inside
  `run`, so a failing step in the middle went unnoticed and a segfaulting smoke test passed.
  - Do: run the step in a subshell, `if (set -e; run); then`, and check the script once against
    a deliberately failing step.
  - Learned on #3's solver spike.
- **GCC has no ThreadSanitizer on macOS arm64.** A TSan build needs Clang and libc++, and so does
  every C++ library it links (the e-graph spike needed a second HiGHS build).
  - Do: plan TSan runs on macOS with Clang from the start, or run them on Linux.
  - Learned on #3's e-graph spike.
- **ycxx's ThreadSanitizer build runs on a Mac in the `gcc:16` image.** The arm64 image's GCC
  16.2 ships libtsan, and Docker Desktop's VM has `vm.mmap_rnd_bits` at 18, under TSan's limit of
  28. Install cmake and ninja-build, mount the checkout, keep the build in a Docker volume, and run
  `YCXX_TSAN_BUILD_DIR=/build tools/tsan`. It took about 25 minutes. The CI job's first run took 47 (17 of them
  building GCC on the cache miss), and a dispatch round trip costs more than a local rerun.
  - Do: run tools/tsan this way before dispatching the nightly job. A canary keeps a clean run
    honest: reintroduce a known race (here, the deque's fence-based push) and see the test fail.
  - Learned on #105.
- **A sanitizer build's libycxx is the compiler's, not the programs'.** #390 pointed ycxx's hosted
  Linux link at the build tree's libycxx archives. In the TSan build those are instrumented, so
  every program ycxx linked failed on undefined `__tsan_*` symbols, and the nightly TSan job stayed
  red for eleven nights while its failure list grew from 3 to 13 tests. The PR gates never build
  with a sanitizer, so nothing caught it before main.
  - Do: when ycxx starts to use something of its own build as a runtime for the programs it
    builds, take it from `ycxxc_program_runtime` (cmake/ycxx-program-runtime.cmake), and dispatch
    the nightly with `tsan-only` before merging.
  - Do: read a red nightly the day it turns red; a cause that is new to a tracking issue gets its
    own issue then.
  - Learned on #3743.
- **GCC 16.2 can write a module interface it cannot read back.** Adding a member of a new struct
  type to `pipeline::TranslationUnit` (a reflection-serialized engine value) made every importer of
  `ycxx.pipeline` fail with `failed to read compiled module cluster N: Bad file data` and `failed
  to load pendings for 'std::__y1::allocator'`. Deleting the `.gcm` and rebuilding writes the same
  broken file; `std::map` for `std::unordered_map` and moving coroutine bodies out of line did not
  help. The same struct as a member of another value (`FrontResult`) was fine.
  - Do: when this message appears after an edit to a module interface, bisect the edit (comment
    out the new member and its uses) instead of rebuilding; move the member to another type.
  - Learned on #115.
- **Item ids hash the syntactic scope, so two classes of one name share their members' ids.**
  `Program::index(ItemId)` maps an id back to an item. `struct Kind<T*> { int get() const; }` and
  the primary `struct Kind { int get() const; }` gave both `get` items one id, and instantiating
  from the partial specialization used the primary's member, then crashed in `std::map::at`.
  - Do: when a construct adds another definition of an existing name (specializations, and
    later redeclarations of anything that has members), check that its member items' scope differs.
    The splitter now scopes a class's members by its template-id (`class_scope`).
  - Learned on #88 step 3.
- **A probe script run from the worktree writes its files into the commit.** An audit script
  that wrote its cases to relative paths was run with the worktree as the working directory.
  `git add -A` then committed 39 probe `.cpp` files at the repository root, and only the review
  caught it.
  - Do: write probe and scratch files under the session's scratchpad by absolute path, or `cd`
    into it in the same command. Before committing, check `git status --short` for files you did
    not mean to add.
  - Learned on #212.
- **"Not supported yet" on malformed input reads as "the feature is missing".** A class missing
  its `;` swallowed the next declaration and was reported as "'struct' is not supported yet",
  and the user concluded classes did not work.
  - Do: when a feature lands, feed it the common mistakes (a missing `;`, `}`, `)`, `:` or name,
    a stray token). Check that each gives a syntax error on the line Clang and GCC use, not a
    not-supported message or silent acceptance (`tests/own/syntax`).
  - Learned on #212.
- **Template parameters are positional, so "the current instantiation" is a property of the
  point, not of the type.** `R<T>` written inside an alias template `template<class T> using RT =
  typename R<T>::type;` is the same entity as `R`'s own current instantiation, because both `T`s are
  (depth 0, index 0). Looking members up early in "any class that is a current instantiation"
  read the primary template's member where a partial specialization's was meant.
  - Do: look a dependent class's members up early only when it is the class whose
    member-specification is being read (`Sema::current_class`), or when matching an out-of-class
    member definition against its own class.
  - Learned on #88 step 5.
- **Accepting a template can make a header reach an analysis order nothing reached before.** #1243
  made `numeric_limits` a class. Its base is completed while another class's member is declared,
  which analysed later partial specializations and re-entered that class (`<vector>` crashed).
  Every own test passed; only the `<vector>` draft examples in the core stage crashed.
  - Do: before the review, compile a list of standard headers with the base's binary and yours, and
    compare error counts and crashes. The check itself must read an item only after `passes`, or
    `unit.pipeline_incremental` re-analyses unrelated groups (#947).
  - Run `git status` after `git merge -q … | tail`: the pipe hides a conflict's exit code, and a gate
    ran for half an hour on a half-merged tree.
  - Learned on #1243.
- **The item splitter guesses from tokens, and a wrong guess is silent.** It decides what a
  namespace-scope item or member declares from tokens alone.
  - `typedef __remove_cv(const int) T;` was split as a function named `__remove_cv`, so `T` never
    existed and only its uses failed, far away (#211).
  - It read `requires` after any `&&` as a requires-expression. While templated members with `&&`
    were rejected, that guess was never reached. Once #311 accepted them,
    `int a() && requires (C) { … }` took its `(…)` and `{…}` as the expression's parts and ran the
    next member's body: a miscompile that every own test missed and an independent review caught.
  - Do: when adding a specifier that takes parentheses (`decltype`, `__attribute__`, the type-trait
    built-ins), or when a gate stops rejecting a token form, grep `items.cppm` for the token. Test
    the form in a namespace-scope typedef, variable and function template, and as a member followed
    by each thing that can come next (a requires-clause, `noexcept`, `->`, `= 0`, `= delete`, a
    body, another member).
  - Rule: AGENTS.md ("While working"). Learned on #211 and #311.
- **Bound splitter lookahead at the delimiter it classifies.** Two base-clause prototypes in
  #1454 searched for a matching closing angle. Repeated failures rescanned the suffix, and a
  false match skipped a real class body and reached a trailing declarator. For the supported
  braced casts, the tokens immediately before the brace cannot end a valid base-specifier.
  Restrict the scan to that brace group and stop at another opening brace. Keep a valid class
  with a relational base argument and a trailing declarator in the recovery checks. Count token
  reads on repeated unsuccessful comparisons before extending an ambiguous scan.
- **The Clang oracle is upstream Clang (the driver's toolchain), not `/usr/bin/clang++`.** Apple
  Clang and upstream Clang differ in ABI corners: on arm64 macOS, Apple Clang 21 passes a class
  with a user-provided move constructor in registers, while Clang 23 and GCC pass it by address
  (#230). Mixed-object checks done by hand against Apple Clang all passed, then the `PEER:` test
  crashed under the driver.
  - Do: for ABI checks, compile with the driver's Clang (`tools/test` prints its path; see
    `tests/driver/kinds.py`), and try GCC too. When two compilers disagree, cross-link their
    objects to find out which convention each one uses, and ask for a decision (#230 chose the
    oracles by default, with `-fclass-call-abi=apple` for Apple Clang).
  - Learned on #116.
- **Link a draft example that leaves a name undefined in a discarded statement.** Keep the
  discarded operand undefined and call the function from a linked program. When the same
  example has recursive pack expansion, make each call observable so the test checks the
  pack's order and termination.
  - Learned on #2377.
- **A recovery loop that may consume nothing hangs only on real headers.** The requires-expression
  loop skipped to `;` after a failed requirement; at a `}` that consumed nothing, so 17 draft
  tests that include libycxx timed out while every small test passed. The next symptom, a 2×
  slowdown on the same tests, came from the new code asking the stand-in's linear lookup twice as
  often, not from the new code itself.
  - Do: give every parse loop a progress guard (`if (i_ == before) bump();`). On a timeout, run
    the one test under `perl -e 'alarm 20; exec @ARGV'`, then `sample` it: the hot frames name the
    loop or the lookup at once. Compare against main's binary before optimizing the new code.
  - Learned on #88 step 6.
- **A new `case` inserted above a fallthrough group joins it.** `case Tk::kw_static_cast:` was
  added under `float_lit`, `[`, `operator` and `~`, which had fallen through to "not supported";
  `1.0` then said "expected '<'", and calls with a floating argument failed far from the cause.
  - Do: give a new case its own body, and read the cases above it before inserting.
  - Learned on #88 step 6.
- **"As other compilers do" is a claim to check against the oracles before coding it.** #229's
  decision said to drop system headers' warnings "as other compilers do". The first version
  dropped `#warning` too, and its tests failed with Clang and GCC as the compiler under test:
  both report `#warning` from a system header (`-W#warnings`, `-Wcpp`).
  - Do: when a decision names other compilers' behaviour, write the test first and run it with
    `tools/test --cxx clang` and `--cxx gcc`, then implement what they do.
  - Learned on #229.
- **Read a clause's list item numbers from the pinned draft, not from an issue.** #1852 cited
  [over.ics.rank]/3.2.6 for the qualification-only tie-break; in the pinned draft it is /3.2.5,
  and /3.2.6 is the reference-binding rule ycxx's comments and docs/compatibility.toml already
  cited by that number. Mixing the two would have made the comments contradict each other.
  - Do: before citing a numbered item, find it in the pinned draft's `source/*.tex`
    (`tests/draft/PINS`; `tools/draft-examples` downloads it into `build/spec-cache/`).
  - Learned on #1852.
- **`ycxx cxx` runs through a resident daemon, which outlives a rebuild.** After #139 made the daemon
  the default, a hand-run `ycxx cxx` after `cmake --build` could be answered by a daemon started
  from the previous binary, and a debug print went to the daemon's stderr, not the terminal: a
  trace that never fired looked like code that never ran. `tools/test` is not affected.
  - Do: run hand checks with `YCXX_NO_DAEMON=1`, and stop your worktree's daemons
    (`pkill -f '<worktree>/build/bin/ycxx daemon'`) after rebuilding.
  - Learned on #88 step 8.
- **Measure aligned allocation at both entry points.** An explicit call to the global
  overload can return an aligned block and release it through the matching delete. A
  `new` expression also needs the over-aligned class layout and automatic overload
  selection. Test each path with the actual pointer alignment and keep their verdicts
  visible in the feature tile. Learned on #2312.

- **Eager implicit declarations can change traces for unrelated source.** Installing allocation
  functions in the shared world interned a `noexcept(true)` value before sema saw any source.
  The ordinary trace's constant IDs shifted even though its source and queries stayed the same.
  - Do: construct the same canonical entities through the existing thread-safe interners when
    sema needs them, and collect the declarations used by each unit for code generation.
  - Learned on #293.

- **An issue body rewritten through a pipe can come out empty, and `gh issue edit` takes it.**
  `gh issue view … | sed … > body.md && gh issue edit --body-file body.md` blanked #88's body once:
  the view returned nothing that time, and the `&&` only checked the redirection.
  - Do: write the new body to a file, check it is not empty (`test -s body.md`, or read it), then
    edit; or write the whole body from what you know rather than editing the old one in a pipe.
  - Learned on #88 step 9.
- **A one-OS test that asserts the other OS rejects the feature makes the parity change edit it.**
  `linux_virtual_consumer.py` checked that Darwin rejected each virtual shape. Bringing the shapes
  to Darwin (#650) meant flipping eleven of those assertions, in a test whose real checks are ELF.
  Most of the Darwin work was lifting `x86_64_linux` checks that guarded nothing target-specific:
  the lowering and the AArch64 back end already handled every shape.
  - Do: state the other host's expectation as "the same as this one" when it is, and gate on the
    target only where the code is target-specific (object format, calling convention). Before
    porting a feature, compile its fixtures for both targets and diff the results.
  - Learned on #650.

- **A dynamic reference upcast has its own result category.** Reuse the base-subobject
  adjustment and apply the target qualifiers and value category to the resulting glvalue.
  Use overloads to check the cast expression directly, since a reference declaration can
  supply its own qualifiers and hide an incorrect expression type.
  - Learned on #2296.

- **Name target capabilities for the operation a caller needs.** The first #1241
  version used `int3_statement_asm`, exposing the x86 mnemonic in a capability
  check. Use a name such as `breakpoint_statement_asm`. Keep the accepted
  mnemonic in the target profile and the machine encoding in the backend.
  When reviewing a capability, ask whether its name would still fit a second
  target that implements the same operation.
  Learned on #1012.
- **On macOS the configured C++ compiler is Homebrew GCC, not the platform's C++ ABI.** Apple's
  arm64 RTTI convention (private-external vague-linkage descriptors, bit 63 on the name pointer)
  and libc++ are Clang's, so a test that exchanges RTTI or `typeid` with peers needs `clang++`
  (`find_program(... clang++)`), not `${CMAKE_CXX_COMPILER}`.
  - Learned on #650.
- **An interactive terminal can deliver a frame in several reads.** In an ANSI diagnostic test,
  read until all required rows have arrived. Keep a slave descriptor open while reading
  short-lived commands because Darwin can discard buffered output at the final slave close.
  Learned on #1857.
- **Keep diagnostic evidence through rendering (#1857).** When overload resolution rejects a
  candidate, its declaration and failure reason are still available. Keep them on the diagnostic
  value and resolve its positions from the current source snapshot. Reconstructing diagnostics
  from stderr loses secondary locations and editor ranges.
- **The cached trace can move a front-end error to the build cell.** A cold trace points to
  `TuFront`, and a repeated build can point to `Build` because its children did not run again.
  Check the report at each selected origin in the stream, JSON, and the interactive pane.
  Learned on #2992.
- **A cached compiler build receives diagnostics from several stages.** Exercise a backend
  rejection and a linker rejection separately. The first should keep the signature and its repair
  guidance. The second should keep both object names and the linker spelling when available.
  Learned on #2809.
- **Writing compiler outputs can fail after the engine has finished (#2508).** Keep the requested
  destination and system error when intermediate I/O uses a temporary path. Emit the client-side
  diagnostic before closing the trace so it remains visible in the browser.

- **Keep both inputs when reporting a duplicate definition.** Two selected archive members can
  share a name. Use their input order to distinguish them and verify the name of each defining
  object in the cold and reused linker reports. Compare the visible labels when deciding whether
  to add ordinals. A raw filename byte and its written escape can display identically.
  - Learned on #2926.

- **Check operand order when changing how the driver represents source files.** Exercise an
  archive before and after the source that introduces an undefined symbol. Compare the default
  object names, dependency files and link results between cold and resident requests.
  [#3416](https://github.com/yrashk/ycxx/issues/3416)

- **Resolve source language at the written operand.** A later `-x` changes only later operands.
  When reducing a command to an editor check, use the selected operand's language even if the
  canonical filename has a different suffix. Test the same path in both orders in a mixed request
  and retain the first matching operand for a path-based check. Forced language options can turn
  an object or depfile spelling into a source operand, so check generated destinations against
  every source before compiling and again before publishing the outputs.
  [#3416](https://github.com/yrashk/ycxx/issues/3416)

- **A tool's stderr is evidence, and the completion tells why the action failed (#2501).** Keep the
  exit status, signal, or missing required output in the headline even when the tool prints its own
  message. Resolve a written generator's location against the manifest that produced the action so
  the receipt stays valid when the declaration moves.

- **A generator can fail while preparing a rule's inputs.** The action trace already knows which
  required output failed. Preserve that diagnostic through staging and guard revalidation, and
  use the failed action as the trace origin. An obsolete action must not become the final error
  after the manifest has changed. Learned on #2975.

- **Compiler fallback cannot repair a blocked workspace directory.** Keep the filesystem path,
  entry type or operating-system error with the setup diagnostic. Report it once at workspace
  setup and keep candidate-specific tool failures in the fallback loop.
  - Learned on #2697.

- **Keep the manifest bytes that produced an inspection error (#2496).** Use the same parser
  evidence for the target view and catalog. Reparse a candidate insertion before suggesting it,
  and convert the parser's byte position to the displayed line before drawing its caret.

- **A failed manifest parse still belongs to the planning trace (#2613).** Carry its exact
  snapshot and related ranges through build and watch as well as inspection. Compare the
  diagnostic text inside each command's output format, and test that repair resumes the build.

- **Keep planner evidence when inspecting a previously resolved rule.** `ycxx show` had
  the unknown-field error string while build and preview had the written field range and
  spelling help. Preserve that evidence through inspection and use the same planner message
  to render it. Check the ordinary, tree and JSON views against the build report (#3389).

- **Validate rule field names before crossing the JSON worker boundary.** The worker's JSON
  byte offset describes its request and cannot locate the user's input. Use the written field
  range in the manifest snapshot to point at the first invalid byte (#3433).
- **A resolved target still needs to support the command that selected it.** Use the resolved
  rule kind to explain why a library or host executable cannot be built directly. Anchor the
  report at the authored rule token in the workspace manifest. Check build, preview and
  inspection separately because they accept different target kinds (#3473).

- **An emitted field has its own source range.** Keep the range alongside the rule's
  expansion when remapping the lowered declaration to its workspace invocation. Use both
  locations when the target's schema rejects the field, including witness planning (#3432).

- **A library cycle closes at a dependency, away from the declaration header.** Keep the
  traversed edges in order and carry their authored tokens to the planning report. Identify the
  rule output for an edge whose authored token is uncertain.
  - Learned on #2946.

- **A project check can fail to configure before it ever inspects C++.** Place a bad
  rule ID on the manifest key and a bad level on the value. Retain the catalog's
  reason when a rule cannot be enabled. Compare the same report in inspection and
  the selected planning trace. [#3443](https://github.com/yrashk/ycxx/issues/3443)

- **A type conflict needs the earlier declaration that supplied its type.** A first
  declaration can omit an array's bound. Locate the earlier declaration that has
  the bound being compared and test both spans across an include.
  [#3446](https://github.com/yrashk/ycxx/issues/3446)

- **A rule package has its own authored manifest (#2700).** Render parser spans against the
  package's workspace-relative filename and mention the rule that required the package. Check
  both an imported rule and a package used as a compiler probe when testing watch recovery.

- **Rule expansion failures need both sides of the invocation (#2617).** Point to the rule call
  in the workspace and label the offending output using the exact generated text. Reuse the failed
  plan report when replaying a saved expansion and test that watch preserves the earlier executable.

- **Keep generated source-path spans separate from authored tokens.** A rule can copy the
  complete `sources` field or emit a different list. Use the written workspace span for a
  copy. For a changed list, pair the rule invocation with the exact generated entry.
  - Learned on #3181.

- **Wait for the watched file before making a watch test's first edit.** The trace window can
  show its watch title before the first request has installed its file list. Wait for the
  successful request to list the relevant path, then edit it to test the next request. Page
  the detail pane when toolchain search paths push the watched file past the first screen.
  - Learned on #2914.

- **The hosted C++ mode does not establish that libc is linked (#2494).** Select the standalone
  Policies stderr reporter explicitly so bare links keep working. Test the same installed package
  with both interface targets and a failure originating in a separate translation unit. Call
  POSIX signal-set operations unqualified so Darwin's function-like macros can expand.

- **Report the stage that failed when replacing an archive (#2527).** Capture the filesystem
  reason before cleaning up staging files. Use the user's destination path when reporting the
  error and name the operation that failed.
- **Startup warnings belong to the caller's output route (#2512).** Return a diagnostic from
  configuration parsing so a cold compile can include it in its JSON result. A resident process
  reports its startup settings in its own log.
- **Required daemon failures belong to the interactive build.** Publish a failed connection
  event with the same report that the client prints after restoring the terminal. Escape the
  runtime path and verify that an optional daemon failure can still retry locally.
  - Learned on #3155.

- **Resolve the output mode before reporting launcher settings (#2526).** Carry option and
  environment diagnostics through mode selection so an invocation can report the effective setting
  and keep every stderr record parseable in JSON mode.
- **Speculative semantic checks can contain catalog references in decision lists.** Trace the
  diagnostic through the trial before treating the reference as a producer. A predicate that
  only returns a language-failure classification has its own audit entry. Keep the original
  emitters and any later user-facing report in the coverage inventory.
  - Learned on #3029.

- **Two declarators can share a name and a line (#2233).** Match a candidate to its declaration
  ordinal before looking up its name token. Show distinct underlines when notes share a source line.
- **An unreadable input still has an origin.** Keep the operand as written in the per-input build
  result so the compiler and the build trace can identify the same failed input. Test several
  missing operands alongside a readable file with its own diagnostic. Learned on #2220.
- **An option's operand can look like a diagnostic flag.** Keep the first invocation error and
  continue reading presentation flags and query options through the same argument parser. Check a
  late color flag and the same spelling used as the operand of `-o`. An invocation failure can be
  a trace event before there are any compiler queries. Learned on #2506.

- **A written template call and a synthetic demand can share one worklist (#2197).** Keep the
  source range explicitly on written calls. Attach the caller path when collecting diagnostics
  from the worklist so a reused specialization can report the first caller of the current build.

- **A cached warning can be an error for one request.** Apply the command's warning options
  when rendering trace details. Test promotion, ordinary reporting and suppression against
  the same reused build. Learned on #2227.

- **A tentative parse decides on syntax diagnostics, not on errors or on where it stopped.** The
  first #1190 version took a template argument as a type-id only if its parse gave no error. That
  accepted the ill-formed type-id `IC<P(P(p))[1]>` as an expression and hid type errors behind
  expression diagnostics. The second version took "the parse reached `>`" instead. But the
  declarator parser reports `unexpected identifier` and then keeps going to the argument's end,
  so `bool(&g)` stayed a type-id.
  - Do: use `Sema::has_syntax_error_since` (expected or unexpected tokens) together with the end
    position. When both readings fail, report the diagnostics of the reading the grammar prefers.
  - Learned on #1190.
- **Draft and published AST node handles use separate storage.** The parser can read a draft
  through its builder. A tree walked after commit uses the interner. The numeric handle does
  not identify which storage owns it.
  - Pass the storage context when a helper reads both. For a draft that adopts a published node,
    look up the adopted node through the builder before reading it from the interner.
  - The discarded-cast and `noexcept` probes exercise both paths. OpenMP full unroll in #2836
    also probes committed loop controls. Read an adopted literal through the interner and
    adopt an interned child before recursively probing it.
- **A written cast can start before its typed conversion.** A conversion to `void` created
  at its operand must retain that operand's relative offset when the parser attaches the
  earlier cast spelling. A later diagnostic can then point to the allocation inside the cast.
  - Learned on #3011.

- **A trait that answers "no conversion" must find every conversion the language provides,
  recorded or not.** The first #1680 version answered `__is_convertible(closure, int (*)(int))`
  false. A closure's conversion function is not a recorded member, so the class looked like it
  had none. Overload resolution finds it as the invoker (`closure_invoker`). The old code
  diagnosed the case. The new code gave a wrong answer without any diagnostic.
  - Do: before a new path turns "unsupported" into `false`, probe closures, members of bases,
    templates and implicitly declared members against both oracles. Answer `no` only where every
    source of the conversion has been looked at. Otherwise keep the diagnostic.
  - While iterating on a change, use `tools/build --no-smoke`. The full smoke ctest took over 20
    minutes at a load average of about 20, and its daemon timeouts said nothing about the change.
  - Learned on #1680.
- **Select a conversion function on the operand itself, never on its lvalue-to-rvalue copy.**
  `static_cast_to` and the end of `convert` call `rvalue(e)` before the standard conversions.
  For a class operand that copy is a non-const prvalue, so a `&&`-qualified or non-const
  conversion function looked viable on a `const` or lvalue object, and two reject tests were
  accepted. The first gate run of #340 caught it.
  - Do: try `select_conversion` before any `rvalue(e)`. If nothing is viable on the real operand,
    report the failure from there and do not fall through to a path that copies it.
  - Learned on #340.
- **A trial built on `convert` inherits every gap `convert` reports as `no_conversion`.** #1772
  ran each trait's operation (`T t(declval<Args>()...)`, `declval<T>() = declval<U>()`,
  `To test() { return declval<From>(); }`) as an unevaluated trial, and read immediate-context
  diagnostics as `false`. `convert` reports qualification conversions through arrays of unknown
  bound and member-pointer levels as `no_conversion`, so four true traits came out false. Two
  more wrong answers followed. The copy- and direct-initialization answers agreed while
  selecting different conversion functions, so the nothrow check read the wrong one. And
  `__is_trivially_assignable` shares `assignability_expr` and reached the trial as plain
  well-formedness.
  - Do: before trusting a trial's `no`, guard the operand forms its builder is known not to model
    (here `similar_types` returning none). Grep every caller of the function you route through
    for trait variants you did not mean to change. Probe a broad set against both oracles, and
    compare all ycxx-XFAIL tests before and after: `tools/test --fast` skips them, so a wrong
    answer hides there.
  - Learned on #1772.
- **A trait trial reads `false` only from the diagnostics it lists, so a new wording of a
  deleted function hides from it.** `trial_initialization` accepts a fixed list of
  immediate-context diagnostics. `closure_assignment` and `const_member_assign` both report a
  deleted copy assignment, but neither was on the list, so every assignability trait on a
  capturing closure, and on a class with a const member, said "not supported yet". That stopped
  10 of 89 programs of the header-used sweep at `std::thread`.
  - Do: when you add a diagnostic for a deleted, inaccessible or ambiguous function, add it to
    `immediate_initialization_failure` too, and probe the trait forms on the class.
  - Learned on #3715.
- **`Classes::classes()` is a span over a growing vector: copy it before a loop that calls into
  `Program`.** #1154 added `Program::base_offsets` calls (a fresh `Sema`, which can analyse and
  publish classes on demand) to `unit_of`. An existing loop over `classes.classes()` then read a
  freed buffer and failed `Classes::rec`'s precondition, but only when compiling and linking in
  one command, and not every time, so it first looked like a stale daemon.
  - Do: iterate `std::vector<EntityId>(classes.classes().begin(), classes.classes().end())`, as
    `unit_of`'s first class loop already did. Reproduce a flaky front-end crash with
    `YCXX_NO_DAEMON=1` in a loop under `lldb -o run -k bt`.
  - Learned on #1154.
- **A header fix can turn draft XFAILs into XPASSes, which `--fast` does not run.** #1855 fixed
  `ycxx/core/urbg.hpp` on `<utility>`'s path. Three draft examples that include `<utility>`, and
  one that #1775's change in the same PR fixed, then passed while still listed in
  `tests/features/ycxx.xfail`. CI's core stage failed on the XPASSes. The local `--fast` gate
  (and `--skip-xfail`) had skipped them.
  - Do: after a change that removes errors from a libycxx header or a common language form, run
    `tools/test core` without `--fast` and remove each XPASS row before pushing.
  - Learned on #1868.
- **A change to what `__has_builtin` answers fails the `compat` CTests, which `--fast` does not
  run.** #645 made the `long double` built-ins native on x86-64 Linux, so `__has_builtin
  (__builtin_fabsl)` became 1 there. `tests/daemon/compatibility.py` still expected 0, and CI
  failed on both hosts after a green local `--fast` gate.
  - Do: when a change alters a `__has_builtin` answer, a predefined macro or a diagnostic text,
    grep `tests/daemon/compatibility.py` and the other `tests/**/*.py` for it, and run
    `ctest --test-dir build -L compat` before pushing.
  - Learned on #645.
- **A standard-library reproducer can stand for several gaps in a row.** #2169 was filed with
  `std::vector<std::string> v{"a", "bcd"}` failing at `__is_trivially_assignable`. With the trait
  fixed, the same line failed at `construct_at`: on `main`, a string literal does not convert to
  the `initializer_list<std::string>` element (#2168), so the iterator-pair constructor wins. A
  reduced copy then hit the by-value `initializer_list` ABI gap (#2165).
  - Do: after a fix, rerun the library reproducer and reduce each new error to a library-free
    probe checked against GCC and Clang before deciding which issue it belongs to. Test the fix
    itself with library uses that do not cross the other gaps (copy, assign, insert, erase).
  - Learned on #2169.
- **A bug that reproduces only on the phone can be the order of events, not the device.** The
  playground's terminals showed stray characters after one was closed and another opened (#1990).
  Desktop runs were clean, so the first guesses were touch input and screen sizes. The trigger was
  closing a terminal and opening one while the page was expanded, which only phones do: ghostty-web
  0.4.0 hands memory a closed terminal frees to the next one without clearing it. Checking the
  terminal's own buffer, rather than the pixels, and then a run with WebAssembly frees disabled,
  settled it in two steps.
  - Do: reproduce the user's exact sequence (`tap`, close, new) in Playwright with the device
    emulated. Compare the text written to the terminal with the terminal's buffer before suspecting
    input or fonts.
  - Learned on #1990.
- **A progress bar with a CSS transition never moves when it updates faster than the transition.**
  The playground's boot bar animated its width over 0.25 s, and the download count updated it
  several times a second: each update restarted the transition from where it stood, so the bar sat
  near zero through the whole download and only moved once the updates slowed (#1990). The text
  beside it was right, which hid it; the bar's computed width, logged next to the value it was given,
  showed it at once.
  - Do: give a frequently updated bar no transition, and check a bar by its rendered width in
    Playwright, not by the value the code sets.
  - Learned on #1990.
- **A `*` after a grouped cast operand resolves direct-initializer ambiguity.** In
  `Holder h(unsigned(n) * 20)`, the `*` cannot extend the grouped parameter declarator
  `unsigned(n)`. Keep declaration precedence for `unsigned(n)` and for a pointer inside the
  group, as in `unsigned(*n)`.
  - Learned on #1881.
- **A shared probe prelude can fail every probe for one unrelated reason.** #231's probes shared a
  prelude with an unused `ILd(std::initializer_list<double>) {}` constructor. Each probe then
  reported an x86-64 ABI error at the prelude's line, which looked like a by-value class
  regression in the change. The cause was #2165: a by-value parameter of a specialization that
  nothing instantiates fails the ABI classification even in an uncalled function.
  - Do: when several probes fail at the same line of a shared prelude, compile the prelude alone
    first. Keep preludes to the declarations every probe uses, and put the rest in the probe.
  - Learned on #231.

- **A user-written form that already works is the model for the implicit one, and a replayed
  frame's side tables do not travel with its nodes.** #118 looked like a new constructor-synthesis
  path. A first probe showed that `P() = default;` with the same class-type default already
  worked, constexpr and noexcept included, so the implicit constructor joined the defaulted ones.
  The one bug left was silent: `constexpr P p{};` stored zeros. A replayed default is parsed by
  its own `Sema`, which recorded the nested list's elements in its own `list_elems_`. The caller's
  evaluator found none and folded an empty aggregate instead of failing.
  - Do: before building a path for an implicit or generated form, probe the written equivalent
    (`= default`, an explicit mem-initializer) and reuse its machinery if it works. When a replay
    returns draft nodes to a caller, hand over every per-frame table those nodes are read through.
    Make a reader refuse, not default, when that table is missing.
  - Learned on #118.

- **An example comment can disagree with the adopted wording.** The concept-template ordering
  example names a winner even though its two constraints have no shared atom. The rule in the
  draft and the design discussion in P2841R7 point to ambiguity. A second example from the paper
  exposed a real ordering bug in the same code.
  - Do: compile the pinned example and a reduction from the normative rule separately. Record
    the example's expected failure and use the reduction to verify the compiler fix.
  - Learned on #2246 and #2247.

- **A rejected module interface cannot supply its own importer.** The [basic.link] example
  checks an invalid redeclaration in the interface and two independent conflicts after import.
  GCC and Clang diagnose the interface error before they can write a module file.
  - Do: check the original interface first, then build a second copy with just the offending
    declaration removed. Compile the positive import and the original invalid importer against
    that module file, retaining each expected diagnostic location.
  - Learned on #2472.

- **An unsupported module import can satisfy a negative fixture at the right location.**
  The draft rejects re-exporting an implementation partition at its `export import`
  line. ycxx's unsupported-import diagnostic appeared at the same line.
  - Do: build an interface-partition control in the same ordered case. Check that the
    driver can distinguish rejection of the invalid re-export from rejection of both.
  - Learned on #2372.

- **An independent guard makes constraint self-subsumption observable.** Equal constraints
  give neither overload a strict ordering advantage. Compare `C` with `C && Guard`: the
  latter can win only by matching `C`'s own atoms when the guard contributes a fresh atom.
  Ordinary overloads can check this without relying on constrained template template parameters.
  - Do: call with both constraints satisfied and with the guard unsatisfied. Replace a reused
    atom with an independently declared equivalent predicate and check that the call becomes
    ambiguous.
  - Learned on #2484.

- **Probe a standard-library program on a local merge of every queued PR it needs.** On #1786,
  the branch was stacked on #2136, and `v.push_back({1, 2.0})` stopped in `<vector>` at errors
  that #2123 had already fixed (`'~'`, `'default'`, `'friend'`). Those errors said nothing about
  the member-call change. Merging #2123 into a throwaway local branch showed that the call worked.
  - Do: test a library program on a throwaway local merge of the queued PRs it depends on, and
    keep the PR's own tests to code that compiles on its base. Delete the throwaway branch
    afterwards.
  - Learned on #1786 (#2152).

- **A recorder that runs after the call it describes can read moved-from arguments.** #2392
  recorded `T(args…)` as a dependent value after `functional_cast(t, std::move(args), …)`, so the
  value held no arguments. `ic<T(4) + 1>` built and ran, and substitution formed `int()`, giving 1
  instead of 5. Only the symbol comparison against GCC and Clang (`cvT__E` against `cvT_Li4E`)
  showed it.
  - Do: record a dependent form before the call that consumes its operands, or copy them first.
    Check a new `VDepOp` with a value assertion that a dropped operand would change, and with the
    oracles' symbols.
  - Learned on #2392.

- **A header regression can be an old bug that a new path reaches.** On #2443, `<inplace_vector>`
  started failing `-c` with an unwind-cleanup error, and the suspects were recent exception and
  special-member PRs. The header-free reduction failed the same way on every binary still on disk,
  including one from before the range. The cause was older: specializations that only a
  satisfaction check instantiated were emitted without the definitions they call. The header had
  passed only because other code required those definitions too.
  - Do: before bisecting a header regression, run its reduction on the oldest binary at hand. When
    the reduction already fails there, fix the root cause, and write the test so that nothing else
    in it requires what the probe uses (here, separate `holder`/`box` and `make`/`set`).
  - Learned on #2443.

- **Place cross-unit policy notes from their own source snapshots.** A conflicting registry
  declaration can come from an unchanged semantic result even after its source lines move.
  - Do: keep the declaring unit and token with each note. Resolve the locations when placing
    the diagnostic, and check that a line-only edit moves the note in resident CLI and trace output.
  - Learned on #2495.

- **A source census can miss strings that become compiler input.** The P2688R6 lowerer emits
  directives and assertions as string literals. It can also report issues directly through
  `ycxx rewrite`, and the installed support header has its own assertions.
  - Do: include the generator and shipped headers in the census, and compare generated reports
    with direct lowering reports on the same malformed input.
  - Learned on #2547.

- **Pin the committed ledger when verifying a diagnostic release.** A worktree can contain proof
  for a report that another revision cannot yet verify.
  - Do: use `tools/diagnostics/audit --committed-ledger --main <revision>` with the inventory
    scanner at the selected revision. Use the worktree ledger while developing new evidence.
  - Learned on #2961.

- **An inventory hit is only a starting point for regression coverage.** Reporting paths that
  share a catalog identifier can differ in cause, source mapping, or presentation. A regression
  can verify one surface while a different surface still needs evidence.
  - Do: record the distinct path, ledger anchors, concrete regression, and tested commit. Check
    each applicable surface before counting the path as verified.
  - Learned on #2556.

- **A diagnostic can guide parsing without originating a report.** Tentative parsing and
  substitution inspect records already produced by the compiler. Classify the predicate on its
  pinned lines and keep the producers and presentation paths available for coverage.
  - Learned on #2863.

- **Catalog lookups can appear as separate uses in the inventory.** References that recover a
  code or clause and locate cached text operate on an existing report.
  - Classify the lookup in the pinned inventory and keep the original report and its
    presentation in the verification ledger.
  - Learned on #3085.

- **A public diagnostics example should be reproducible on main.** The compiler, editor, and
  engine trace develop at different rates.
  - Do: use verified reports in the guide, explain which view shows which evidence, and link
    readers to the coverage issue for gaps.
  - Learned on #2763.

- **Effect budget checks can stop before counting calls.** A callee can supply no finite limit,
  and the checker can encounter a `goto` or `switch` before it can verify the caller's limit.
  - Do: carry the limiting contract into both reports. Point at the callee contract or the
    control-flow keyword and give help specific to the reason the check stopped.
  - Learned on #2590.

- **A checked call can fail for different reasons before its effect budget is checked.** A callee
  may lack a contract, or its contract may allow an effect the caller excludes.
  - Do: show the call and the declarations that establish the obligation. Explain the repair for
    each case and link to the project documentation through the shared diagnostic.
  - Learned on #3064.

- **A scoped handler call can name its implementation on a different line.** Nested handlers
  of the same type can bind different functions. Carry the chosen implementation argument's body
  offset from the binding into the report and verify that the selected note points to that binding.
  - Learned on #3211.

- **Check the trace node that owns the diagnostic.** The translation-unit trace had a complete
  macro error while the preprocessing node only had a headline.
  - Do: verify the source range and related locations at the earliest failing query in JSON
    and the terminal trace. Capture source evidence before caching the query value.
  - Learned on #2568.

- **A test launcher change can invalidate diagnostics proof markers.** The daemon supervisor
  kept the original script and arguments, but CMake now resolves the Python command through
  a variable.
  - Do: compare the generated CTest commands, repin only the affected registration assertions,
    and run the strict committed audit. Keep the fixture assertions and their reporting credit.
  - Learned on #3579.
- **An unclassified hosted link input can still be a binary file.** A short ELF header can
  prevent the linker from identifying the object kind even though the format signature is
  present.
  - Do: keep the input in binary diagnosis and preserve the reader's reason. Verify that text
    linker scripts still resolve their inputs and that recompiling the bad object repairs the link.
  - Learned on #3581.
- **Qualified definitions can fail to match an earlier declaration for one specific reason.** An
  exact function-type lookup folds return mismatches into failed name lookup.
  - Do: retain the earlier declaration only if every other type component matches. Keep an
    exact overload ahead of diagnostic evidence, and check a name reached through a using-declaration.
  - Learned on #3591.

- **A checked effect contract can have an inline body that verification cannot use.** Its
  repair differs from a missing definition. The contract can stay on the header declaration
  while a single non-inline body goes in a checked source file.
  - Do: identify the inline definition and show how to move it. For an absent definition, say
    which function is missing from the checked inputs.
  - Learned on #3598.
- **A pragma clause can fail at one operand even when its syntax parsed.** OpenMP `aligned`
  checks the operand type, the alignment value, and prior uses of the same variable.
  - Do: report the specific failure on the relevant pragma token. Put a related note on the
    first item when the name appears twice, and use the same checks for combined and standalone SIMD.
  - Learned on #3611.

- **An include's resolved name can differ from the operand the author can edit.** Say which header
  the compiler searched for, underline the written name or macro invocation, and give advice that
  fits the search form. A direct angle-bracket name is one preprocessing token.
  - Do: keep the header spelling on the diagnostic. Interned name IDs can differ across warm
    and cold sessions after unrelated edits.
  - Learned on #2855.

- **A compiler can fail before its first query starts.** Starting the worker pool can throw
  before there is an engine result to render.
  - Do: report the requested worker count and host failure through the compiler diagnostic.
    Emit a failed trace event for the startup step, and test color and JSON with a process-local limit.
  - Learned on #2624.

- **A single function lookup finds is a plain `DeclRef`, and explicit template arguments on it are
  dropped.** `explicit_template_args` records arguments only on an overload set or a `DepName`.
  So `g<long>(n::S{})`, with one non-template `g` visible, lost `<long>` before ADL added the
  template, and `g<long>(1)` silently called the non-template.
  - Do: give a template-id callee its explicit arguments as an overload set (`adl_template_id`),
    and test a template-id against each lookup result: nothing, one function, several, a template.
  - Learned on #1766.

- **A -fsyntax-only oracle run misses checks GCC makes only in code generation.** GCC 16 refuses
  a variable `__builtin_return_address` level only when it generates code, so the syntax-only
  reject run passed it while `g++ -c` refused it. At -O2 it also took a function returning
  `__builtin_return_address(0)` for a const function and merged two calls of it.
  - Do: when an oracle accepts a reject line, rerun it with `-c` before recording a divergence.
    Call a function whose result depends on its call site through a volatile pointer.
  - Learned on #2097.

- **tools/check-parity sees an AArch64 op only by its `case l2::Op::x:` label in `root()`.** #2097
  dispatched two ops with an `if` in the selector, so the checker said aarch64 did not handle them,
  and the policy step failed linux-x86_64 and linux-arm64 CI.
  - Do: dispatch a new L2 op in `select.cppm` through a `case` label (or a pattern in
    `aarch64.patterns`), and run `tools/check-policy` before pushing.
  - Learned on #2097.

- **An import can fail at a line in a successfully compiled module.** GCC and Clang both accepted
  a module containing a dependent call, then reported the error on that module's source line when
  the importer instantiated the template. The test driver used to expect the error when compiling
  the module itself and stopped before running the importer.
  - Do: record the compile step and source location separately. Check that the provider builds
    successfully and that the importer reports the exact provider location. Move a marker to the
    wrong line or trigger an importer error to verify that the fixture rejects both substitutions.
  - Learned on #2475.

- **A run test of an extension's oracle answers needs every host's oracles before it merges.**
  #2636 merged on Linux CI alone. Its level-1 frame check then failed under GCC on darwin-arm64,
  where GCC leaves a nonzero level unspecified, and every later oracles run on macOS went red.
  - Do: split checks that rest on behaviour an oracle documents as unspecified into their own
    test, so one host's XFAIL does not hide the checks that hold everywhere.
  - Learned on #2661.

- **Two accepted declarations can still collapse into one entity.** A syntax-only
  [temp.over.link] fragment would admit a compiler that loses a dependent return
  expression or merges two equivalent-in-value constraints.
  - Do: select the dependent return types through typed pointers and run both
    bodies. Give the constrained members separate definitions and verify that
    repeating the same written constraint diagnoses a redeclaration.
  - Learned on #2251.

- **A direct class template use can reuse constraint evidence from satisfaction.** A zero
  runtime budget identified the class but omitted the positive-limit check.
  - Do: carry the decided constraint and its range into the diagnostic, show concrete bindings
    at the written specialization, and exercise both a rejected use and a valid requires probe.
  - Learned on #2574.

- **A demand without a written call can still have a written ancestor.** A failed member
  specialization omitted both its member-call site and the outer call that required it.
  Taking the address of a specialization could also hide the outer call from the report.
  - Do: record the span of a selected written member call and walk across demands that lack
    spans when assembling the instantiation notes. Test edits in both the header and caller.
  - Learned on #2230.

- **Retain the failed deduction in the caller and report the inner cause.** A nested
  template definition may fail before it can deduce its return type. Keep that failure in
  semantic analysis, then use its selected call to attach instantiation notes to the
  original error. Preserve genuine uses before a return type is available (#3436).

- **A qualified template friend needs an existing namespace declaration.** Match the template
  head, type and constraints before granting access. The friend remains the namespace's entity.
  - Do: test private access through the selected template and use overload and namespace controls.
    Check qualified friend ADL separately because the reference compilers differ on that lookup.
  - Learned on #1765.

- **A friend template's head in a class template specialization is one level deep.** Its
  constraints name their parameters at depth 1, the namespace declaration's at depth 0, so the
  identity, the satisfaction check and the symbol all need them moved to depth 0. Moving them
  with a parameter per position made a constrained pack a second template (an ambiguous call),
  and `substitute_value` on a type-constraint evaluated the concept with its first argument
  missing.
  - Do: bind the parameters with `Templates::own_args` (a pack's argument is its expansion),
    substitute a normal form with `substitute_constraint`, and a type-constraint's
    `VDepConcept` by its arguments only.
  - Do: compare the friend-only translation unit's undefined symbols with the definitions'
    (`nm`), not with the oracles' friend-only objects: for requires-clauses GCC and Clang
    reference names their own definitions do not provide (docs/compatibility.toml,
    `constrained-friend-template-symbol`).
  - Learned on #1765.

- **Resolve added member defaults at the caller’s source point.** The class record serves every
  call, including calls before an out-of-class definition. Read the definition’s merged
  parameter list only where it is visible. Change and remove a default in a header to
  check that resident callers match cold compilation. Learned on #354.

- **A compatibility warning can keep its oracle policy with a better source range.** The
  over-width bit-field warnings pointed to the member name, or to the colon for an unnamed field.
  - Do: use the parsed width expression and the evaluated width and capacity. Verify that the
    compatibility mode, warning flags, and cached build still decide when it is reported.
  - Learned on #2553.

- **Backend diagnostic ranges must identify the operation that failed lowering.** A function's
  body location points at its opening brace when the x86-64 ABI check rejects the signature.
  Calls such as `get()(x, 7)` also share a start token, although either call could fail lowering.
  - Do: match written items and call targets before attaching ranges, resolve them against the
    same snapshot as preprocessing, and use the shared renderer in the object and trace paths.
  - Learned on #2223.

- **A missing library declaration can hide the behavior a draft example checks.** The chained
  string example stopped at an undeclared assertion, and a defaulted three-way comparison
  stopped at its undeclared comparison category.
  - Do: supply the required declaration in the reviewed fixture or preserve the original check
    through an executable result. Verify the fixture with both reference compilers before
    counting outcomes from the compiler under test.
  - Learned on #2580.

- **An XFAIL hides every gap behind its first one.** `template-pack-base.run.cpp` was marked
  XFAIL for pack using-declarators (#308). Once they worked, it still failed on x86-64 only: the
  `overloaded` class it returns by value has empty bases, an aggregate result layout #641 tracks.
  The arm64 targets compiled it, so the feature was done and the reason was stale.
  - Do: when a feature lands, build each test its XFAIL names for every target
    (`--target aarch64-unknown-linux-gnu`, `arm64-apple-darwin`) before deciding it still fails,
    and point a remaining XFAIL at the issue for the gap that is left, scoped to the target.
  - Learned on #2587.

- **Settle an ABI classification with a mismatched prototype, not with the oracle's code.** For
  #641 the question was which empty classes take a register or stack slot on x86-64. Reading the
  code GCC or Clang emit is not allowed for that, so each shape went through an `extern "C"`
  callee that omits the empty parameter while the caller declares it: if the later arguments
  still arrive, the class takes no slot. Six shapes in both directions, and one aarch64 run under
  `qemu-aarch64`, settled it in minutes. The answer was wider than the old one-byte rule: any
  class whose bases and members are all such classes is NO_CLASS up to two eightbytes. Review
  then found that past two eightbytes the oracles split (Clang: MEMORY; GCC: still NO_CLASS),
  and that the new rule had made `struct { E e[17]; }` match neither: no probe had a shape that
  big, or one whose only content is an unnamed bit-field.
  - Do: for a calling-convention question, write a caller and a callee that disagree on purpose
    about one parameter, build them with each oracle and with ycxx, and run every pairing. Probe
    each size class boundary (1, 2, 8, 16, 17 and 64 bytes) and every member kind that layout
    stores apart (unnamed bit-fields, `[[no_unique_address]]`), not just the shapes the issue
    names. Then keep the agreed shapes as a `// PEER:` run test, which checks both directions in
    CI, and record any split in docs/compatibility.toml.
  - Learned on #641.

- **A temporary path on macOS is not its resolved path.** macOS's temporary directory
  `/var/folders/...` is a symlink to `/private/var/folders/...`. A selftest built its expected
  message from the `tempfile` name while the driver resolves companion paths, so it passed on
  Linux and turned `macos-arm64 (build & ctest)` red on `main` before the build even started.
  - Do: resolve a temporary root (`Path(tmp).resolve()`) before building expected paths or URIs
    from it. Check on Linux with `TMPDIR` set to a symlink to a real directory.
  - Learned on #2683.

- **Qualified destruction combines type lookup and direct dispatch.** In [basic.lookup.qual],
  the type in `C::I::~I()` is looked up in `C`, and the terminal name in `I1::~I2()` takes
  type-only unqualified lookup.
  - Do: use a base subobject with a distinct address to observe the receiver adjustment, and
    compare its qualified destructor call with ordinary virtual destruction.
  - Learned on #2121.

- **A portable guard's compile-time assertion needs its own explanation.** A variant's
  `noexcept(T(...))` checks both constructing the temporary and destroying it.
  - Do: name the selected alternative and both obligations. Test throwing construction,
    throwing destruction, and selecting the safe alternative with native YCXX and external C++20 compilers.
  - Learned on #2546.

- **Template template argument checking already knows which inner argument failed.** Keep
  that evidence when reporting a committed rejection. The number of declared parameters alone
  cannot establish a mismatch because template defaults and packs can accept a different arity.
  - Learned on #3232.

- **A floating literal's type and value come from its spelling and target (#2701).** Keep
  lexer and target-specific sema warnings on their current paths. Name the actual literal type
  and the resulting infinity or zero, and check each compatibility mode's warning controls.
  The `f32` and `f64` suffixes have their own types even when they share storage formats with
  `float` and `double`. Keep those names in preprocessor diagnostics too.
- **A trace summary can repeat a preprocessing error from its child (#2708).** Check the
  Pp event that owns the report and its excerpt in the text stream and interactive trace.
  Verify related notes in the same event when the report has them.

- **A worker may fail before it can produce a diagnostic (#2709).** Inventory thread and pool
  construction even when the source contains no error result. Follow the exception through each
  caller before recording where it becomes observable.

- **The trace detail pane wraps a report independently of the full terminal width.** A budget
  headline crossed rows even in a 240-column terminal because the tree occupies most of the width.
  - Do: match wrapped detail text across rows and check the colors on the rows that carry the
    severity, underline, note, and help. When two reports have equally long spans, check the
    source lines as well as the underlines.
  - Learned on #2586.

- **A per-call effect limit can fail verification before the checker can count uses (#2710).**
  Test the actual blocking statement in the editor and trace. For a callee with no limit, check
  that the report retains the contract in the caller as well as the one in the callee's file.

- **Two effect entries can disagree about the same per-call limit.** Name the effect and show
  both limits in a stable order. A bare effect tag allows unlimited uses per call. Test that a
  repeated identical limit is still accepted.
  - Learned on #3300.

- **An omitted argument can call an effectful function before the named callee runs.** Verify
  that the diagnostic connects the authored call to the omitted argument and shows the
  applicable contracts. A repair using an explicit argument exercises the same named callee.
  - Learned on #3284.

- **An unfinished linear obligation can have two different source locations.** Carry the
  operation or scope exit as the primary span. Keep the owner's initialization as related
  evidence. For a call nested inside a non-throwing expression, retain the inner operation
  whose exception ends the checked path. A parameter without a body-relative location still
  has an incoming obligation that can be named in a note.
  - Learned on #2999.

- **A wrong variant alternative and an already extracted owner need different evidence.** Keep
  the written selector as the primary range. Use the dataflow state for the alternatives that can
  reach it. When a predecessor has taken the active value, show that earlier extraction and
  explain that the obligation now belongs to the extracted owner.
  - Learned on #3005.

- **An ownership checker can stop while a resource is still live.** A generic unsupported-flow
  message hides which construct stopped verification and which ownership evidence the checker had.
  - Do: underline the construct and name a resource only when the known incoming state supports
    the note. Keep the diagnostic tied to verification of that construct.
  - Learned on #2634.

- **An object-only policy report can show the function signature.** The checked link has the
  ABI symbol and the object format even after the written declaration is unavailable.
  - Do: decode Itanium C++ names for display only, accounting for Mach-O's extra underscore.
    Keep the raw symbol as a quoted fallback when the name has no supported decoding.
  - Learned on #2718.

- **Independent build entry points need to request planning evidence.** The read-only preview
  shared the planner with builds but discarded its structured source information by taking only
  the fallback error string.
  - Do: verify authored and cached generated failures at the preview entry point. Check that
    previewing a cold rule leaves the workspace build state empty.
  - Learned on #2706.

- **A checked link can emit trace events after its diagnostics record.** Selecting the final
  JSON line missed valid reports when parallel trace work finished later.
  - Do: find the diagnostics record by its field and the origin by its failed `Link` event.
    Compare both with plain stderr, including which object and evidence the report names.
    The detail pane can wrap a demangled function name and the cause across lines. Check the
    full cause across those lines and check the red label on the line naming the input object.
  - Learned on #2717.

- **A runtime budget's minimum is part of the type constraint.** Verify the stated maximum
  in the compiler report for a directly named invalid budget. The generic type requirement
  should evaluate cleanly, and an empty static effect set remains available.
  - Learned on #2546.

- **A rejected ownership annotation can share its attribute list with valid annotations.**
  Keep the written width of each expression and underline the rejected value. Verify that
  moving a misplaced annotation to the type actually registers the intended ownership mode
  or transfer. Learned on #3294.

- **A standalone policy guard has its own reporting surface.** Run the consuming program to
  check its diagnostics. The compiler's editor or trace tests exercise a different phase.
  - Do: compare piped text to the live terminal with ANSI and verify the termination behavior
    for hosted reports, default traps, and disabled checks.
  - Learned on #2728.

- **An evaluated ownership annotation still needs its written expression.** Store its token
  width with the evaluated value. Check the second expression of an annotation list to verify
  that the registry highlights the offending declaration annotation.
  - Learned on #3294.

- **An invalid hosted diagnostics setting must reach the configuration assertion.** Check the
  exact enabled value before including hosted headers. A freestanding build can then explain
  the invalid setting and offer the usable compiler flags.
  - Learned on #3163.

- **A missing command argument and a missing manifest reference have different locations.**
  The target lookup once attached both reports to the manifest's first line or a single point.
  - Do: report an unknown command target with invocation context and instructions to list targets.
    Underline a written dependency name where its spelling survives rule lowering.
  - Learned on #2730.
- **An engine cell can carry the same diagnostic as its error and its value.** Lowering can
  attach the failed result to both fields in the trace.
  - Do: render the identical text once in the error pane, where the source and help receive
    diagnostic colors. Exercise error navigation against the actual terminal frame.
  - Learned on #2742.

- **Drain diagnostic output before closing the last terminal descriptor.** A short-lived macOS
  project command returned the expected exit status with empty captured terminal output.
  - Do: keep the parent pseudo-terminal slave open while collecting stderr. Drain the master
    after the child exits, and capture stdout independently so a full pipe cannot block the child.
  - Learned on #3295.

- **CI can run the test driver from a shallow checkout.** The inventory scanner's regression
  originally needed a historical commit that the ARM job's two-commit checkout lacked.
  - Do: exercise scanner rules with self-contained input in unit tests. Use the pinned inventory
    audit in a checkout that contains the baseline to verify the source anchors.
  - Learned on #2709.

- **Check local symbol spelling alongside module attachment.** GCC and Clang omit the module
  component and put `L` on an ordinary namespace static function's unqualified name. A qualified
  definition can inherit internal linkage from a prior `static` declaration. Check the local symbol,
  its local class members and function-local statics, and the external module names. (#193, #2896)

- **An IR fixture parser and an IR display have different callers.** Check the tracked callers
  of `ir::parse` before classifying its error results. The pinned parser's callers are all unit
  tests. Trace displays use `ir::print` and carry their own reporting routes.
  - Learned on #3291.

- **A readable function signature can represent several linker names.** The Itanium ABI gives
  constructor and destructor variants distinct names even when they demangle to the same signature.
  - Do: place the readable name first in a native link error and retain the exact linker name
    as context. Use the object format when removing its external-name prefix.
  - Learned on #2754.

- **Project trace regressions can wait for the diagnostic itself.** The compiler trace's
  completion sentence failed to synchronize the project-build browser in the generated-rule test.
  - Do: wait for the trace to open, navigate to the error origin and check the rule failure,
    its source evidence and the repair in the detail pane.
  - Learned on #2733.

- **A variadic callee can disagree with its own compiler's callers.** GCC 16.2's callers omit a
  24-byte class of empty classes through an ellipsis, but its variadic definition with such a
  fixed parameter starts the ellipsis three words further on the stack. A probe that pairs only
  a caller with a callee of the other compiler misses it.
  - Do: run every caller–callee pairing of each compiler, itself included, with enough leading
    arguments to exhaust the registers. Have the callee read the values back rather than
    returning a pass flag, so a skipped slot shows which side moved.
  - Learned on #641.

- **A compatibility mode's trait and its call rule are separate facts.** Under `-fcompat=gcc`,
  `__is_trivially_copyable` of a class with a volatile class member already matched GCC, so the
  mode looked done. Its call rule still read the deleted copy, and x86-64 Linux refused the class
  by value. A class holding such a class, which GCC also passes in registers, needed the rule
  carried through its subobjects.
  - Do: for an ABI divergence, probe the trait, the call (registers or address, by a callee
    that reads the first argument register) and a class that contains the shape, in every mode.
  - Learned on #641.

- **A lambda coroutine does not copy its closure.** The closure is the call operator's object
  parameter, a reference, so [dcl.fct.def.coroutine]/13 copies only the other parameters into the
  frame. #318's lambda test first called a lazy generator lambda as a temporary inside a function
  template and resumed the generator after the template returned: it read a dead closure, and
  the wrong output looked like a sema bug in the new template path.
  - Do: in a coroutine test, keep a lambda alive until its coroutine finishes, or capture
    nothing the body reads. When one output differs, check object lifetimes before debugging
    the compiler.
  - Learned on #318.

- **A related policy declaration can have a point without a token range.** Proposal lowering
  can retain the original location when the diagnostic cannot show a source excerpt.
  - Do: format the point using the same note placement helper for registry conflicts and
    ownership or effect checks. Exercise this fallback with a lowered ownership conflict.
  - Learned on #2705.

- **A project build can fail after the compiler produces an executable.** The publisher stages
  the output and its runtime assets, then installs them or restores the previous executable.
  - Do: keep the failing publication step and path in the shared report. Carry restoration
    results as notes so they remain visible in the CLI, watch, and the failed trace event.
  - Learned on #2588.

- **The Link trace callback renders native errors and checked-policy messages.** Both arrive
  through the same event but use separate code paths.
  - Do: pin a native duplicate definition and a checked effect-bound mismatch separately.
    Verify the owning Link event and the report shown to the caller for each path.
  - Learned on #2774.

- **Two nested teams can make sequential tests miss contention-group overcommit.** Either team
  can legally reserve the remaining workers first. Hold both primary threads at a rendezvous
  and compare the unordered team sizes. A second round with two initial pthreads checks that
  the first reservation was released and that the groups have independent budgets.
  - Learned on #2747.

- **An ignored once directive can be written as a pragma or a pragma operator.** Both spellings
  need the same advice during preprocessing and compilation. A `.cpp` can be compiled directly
  and included in a unity build, which still uses the directive to suppress repeated inclusion.
  - Learned on #2850.

- **A linker input can fail before a Link event exists.** A directory named like an object file
  once reached the ELF parser and produced a truncated-header error. A missing object failed the
  command while the compilation events all appeared successful.
  - Do: preserve the file-system cause while opening the input and report the output named by the
    invocation. Put the same report in a failed trace event once the source files have compiled.
  - Learned on #2832.

- **Explicit shared inputs go through format-specific readers.** Linux shared objects and Darwin
  dylibs take different driver paths before a link starts.
  - Do: choose the target explicitly, verify the failed input's report, then build the library
    and link again with the same arguments.
  - Learned on #2847.

- **A POSIX path can contain bytes outside UTF-8.** Trace keys, diagnostic text, and compiler
  paths can carry those bytes even if an invalid source span is omitted.
  - Do: test the whole JSON Lines stream with a strict UTF-8 decoder. Preserve valid text and
    show invalid bytes with visible hex escapes at the serialization boundary.
  - Learned on #2777.

- **Overload candidates can bind the same template parameter differently.** For a failed
  member template constraint, collect scalar bindings while resolving names in the written atom.
  An inherited member uses its declaring class's arguments. Keep each binding with the atom
  that used it so one candidate's evidence stays with that candidate.
  - Learned on #2830.

- **A class constraint diagnostic spans the use and the declaration.** Both locations can move
  while the editor keeps its buffers open.
  - Do: observe the moved ranges at the specific editor version. Check the complete report at
    the owning trace event and the written specialization and requirement in a real terminal.
  - Learned on #2781.

- **An identical spelling in a borrow initializer can name the new reference.** Use the
  resolved local slot to identify self-reference. Keep the written initializer as the primary
  range and the new declarator as a related range. Exercise a shadowed outer borrow so the
  diagnostic cannot accidentally point at the earlier reference.
  - Learned on #3328.

- **An orphaned barrier must bind to the caller's current team.** Exercise a barrier in
  an ordinary helper and run two nested teams through different synchronization rounds.
  Keep each team's barrier lifetime tied to formation and join.
  - Learned on #2748.

- **Explicit OpenMP data sharing follows the resolved object.** A shared name keeps
  its original address. Each worker binds a private name to its own storage. Editing
  only the clause macro should change the affected function and preserve cold and
  resident artifact parity.
  - Learned on #2753.

- **An invisible manifest character needs a name and a visible landmark.** A caret at the end of
  the line can mark a line break correctly and still leave the cause unclear.
  - Do: name the offending character, point to the opening quote, and show a supported escape
    when one exists. Check the same placed report in the terminal and the owning trace event.
  - Learned on #2789.

- **Team launch and reduction completion are separate effects.** Exercise combined loops
  with and without the accumulator in one linked program. Compare the same logical iteration
  ownership after a schedule-only edit in cold and resident compilation.
  - Learned on #2752.

- **A discarded `if constexpr` branch in a template still has a definition to check.** Clang
  rejects a non-dependent `__builtin_convertvector` operand or destination there; GCC waits for
  an instantiation, which a discarded branch never has. A first fixture that widened through a
  plain `long` passed GCC and failed Clang.
  - Do: make every type a discarded-branch fixture relies on depend on a template parameter, as
    `<simd>` does, and run both oracles before writing its marks. Record a split like this one in
    docs/compatibility.toml with a `-fcompat=gcc` case.
  - Learned on #2785.

- **A parallel structured block can be a single statement.** Use distinct observable effects
  in an expression, a selection, and an iteration statement. Verify that associated statement
  parsing still rejects a transfer across the outlined boundary.
  - Learned on #2755.

- **An interactive note can wrap inside its source location.** Give the fixture a long path,
  verify the ANSI color on the wrapped rows, and check the complete note after joining them.
  The ordinary terminal and editor checks can still require the exact location.
  - Learned on #2846.

- **Standalone preprocessing still needs a trace origin when it fails.** The driver can return
  a complete `-E` diagnostic even while its trace viewer has no selectable event.
  - Do: capture the placed errors as the driver renders them, then attach them to an event for
    the source. Keep stdout and warning policy the same in regular, JSON, and interactive requests.
  - Learned on #2885.

- **An unresolved C++ symbol needs its referring object and requested signature.** A link-time
  failure may have no reliable source expression. Carry the raw symbol and referring object from
  resolution, then render the demangled name, link output, and repair in the shared diagnostic.
  - Do: link a mismatched declaration and definition, then repair the signature and link again.
    Check the `Link` event and the reused `Build`, which owns the same report on a cache hit.
  - Learned on #2873.

- **A reused project failure can hide the query that reported it.** The final build summary
  still has the link errors even when the trace contains only the reused workspace query.
  - Do: keep the shared linker report on the failed workspace result. Let the trace select the
    original linker when it ran and the reused workspace when it is the only event present.
  - Learned on #2890.

- **Carry individual linker diagnostics through project results.** Flattening them into the
  build's text entries loses the terminal's severity styling and the roles of notes and repairs.
  - Do: pass the shared records through the daemon and render them in the client. Preserve the
    order and boundaries of the existing JSON entries, and keep tool output in its text stream.
  - Learned on #2900.

- **A successful tool can still leave an invalid project output.** A missing file, a directory,
  and a file shared by two output names require different repairs.
  - Do: retain the collection failure and earlier output's identity. Place the written filename
    ranges against the manifest bytes used for planning and carry the same range into the trace.
  - Learned on #2965.

- **An outlined OpenMP call uses the normal C++ function ABI.** Link the called function from
  a separate object and exercise both normal hosted mode and `-fno-exceptions -nostdlib++`.
  Compare cold and resident artifacts to catch missing call dependencies in the outline.
  - Learned on #2757.

- **Inspect macro expansions before attributing an oracle failure to the feature under test.**
  The OpenMP firstprivate example reached a glibc assertion that uses the GNU expression marker.
  A one-line assertion reproduced the same parser failure without OpenMP. Keep assertions active
  in the resulting libc fixture.
  - Learned on #1913.

- **Atomic updates inherit the operand sequencing of the C++ expression.** A compound
  assignment evaluates its right operand before computing the object address. Keep that order
  when lowering to an atomic read-modify-write and evaluate each written operand once.
  - Learned on #2773.

- **Older hint examples can use bit patterns outside the current OpenMP enumeration.** Check
  both the advisory semantics and the allowed constant values. Keep the atomic operation
  unchanged, diagnose invalid bit combinations in spec mode, and record the legacy cases
  that reference compilers accept.
  - Learned on #2773.

- **Oracle syntax checks can miss invalid data-sharing attributes.** GCC accepted a reduction
  on the predetermined private loop index in syntax-only mode and diagnosed it when compiling
  an object. Probe the object stage and check the enclosing object's value when an oracle accepts
  an explicit `shared` clause.
  - Learned on #2775.

- **Critical names are global and the locks are local to a contention group.** Separate
  translation units must resolve the same spelling to the same group lock. An
  independent pthread can enter a critical region under that spelling while the first
  group holds its lock. Drop the group metadata mutex before waiting on any region lock.
  - Learned on #2784.

- **A floating atomic update can compute at a wider type than it stores.** Preserve
  the ordinary C++ arithmetic conversions and narrow the result at the write.
  Retry compare-and-exchange with the observed representation and keep the user
  operand and address outside the loop.
  - Learned on #2790.

- **Lock syntax acceptance and runtime availability can differ.** Both reference
  compilers accept the hinted initializer, while the installed GCC runtime lacks its
  symbol. Check linking separately from syntax and keep a blocking-versus-testing
  witness with another worker holding the lock.
  - Learned on #2792.

- **A conforming opaque handle can use a native pointer type.** A wrapper class can introduce
  class-array allocation requirements even though the underlying object is allocated by the runtime.
  Test the published array-based lock examples with the project's public header.
  - Learned on #2792 and #2794.

- **A combined OpenMP directive can apply data clauses to different constituents.**
  Check which directives receive each clause before diagnosing a duplicate attribute.
  Probe the equivalent nested spelling separately when an oracle rejects the combined
  spelling.
  - Learned on #2794.

- **A rank filter does not add a synchronization point.** Use separate release/acquire
  handshakes to show that a peer can reach the construct after the selected thread has
  entered and can leave while the selected thread is still executing its body.
  - Learned on #2797.

- **A worksharing region must restore the enclosing item's storage at exit.** Use an
  orphaned loop with task-local originals, then use a second worksharing loop to observe
  the originals. This catches a leaked private binding without introducing a race if
  the first loop accidentally accesses its original objects.
  - Learned on #2798.

- **A reduction clause alone can require an enclosing capture.** Include a case whose body
  never names the reduction variable, and pair it with private originals initialized to
  different values. The first test checks the clause's implicit reference. The second checks
  that the common contribution is applied to every original once.
  - Learned on #2803.

- **An invariant bound expression can read more than one local.** Test direct writes to every
  operand, and exercise a valid expression with a negative intermediate and positive inclusive
  bound. The whole bound still uses native C++ expression semantics before the loop computes its
  widened trip count.
  - Learned on #2804.

- **An OpenMP wall-clock origin can vary between threads.** Test elapsed time and positive
  resolution independently within each participating thread. Use an interruptible short
  sleep and handle interruptions so scheduler delays do not invalidate the test.
  - Learned on #2806.

- **A reduction on a reference updates its original referent without rebinding the reference.**
  Use a shared reference with an unambiguous enclosing data attribute, and pass distinct
  task-local objects by reference to the private-original control.
  - Learned on #2808.

- **An empty loop can still assign to a predeclared induction variable.** Test a sentinel
  distinct from the initializer and verify both static ownership and the completed sequential
  value. The OpenMP induction-specific rule applies even when the first condition is false.
  - Learned on #2812.

- **Atomic extrema checks need signed values and both comparison orientations.** Use disjoint
  candidate data and a join before checking the result. Include an update whose condition
  fails and separate that unchanged value from successful compare-and-exchange cases.
  - Learned on #2817.

- **OpenMP can specify a stronger order on failure than on success.** Test acquire success
  with sequentially consistent failure. Add a separate publication witness whose acquire
  ordering comes from a failed comparison.
  - Learned on #2823.

- **Firstprivate copies use the encountering task's value.** Snapshot referenced items
  before launching the team, then initialize separate objects from the snapshots. Check
  private addresses while their lifetimes overlap and check the enclosing values through
  aliases established before the region.
  - Learned on #2826.

- **A list-free OpenMP flush has the corresponding C++ thread-fence order.** Use
  relaxed atomic publication between the writer's release-side fence and the reader's
  acquire-side fence. Check code generation separately for the full x86-64 fence
  because native ordering can otherwise let the publication test pass.
  - Learned on #2828.

- **Validate the placement of OpenMP standalone directives independently of their clauses.**
  A successful named flush lookup can expose an invalid immediate substatement that earlier
  diagnostics hid. Check selections, iterations and labels, and keep braced controls and the
  unchanged ARB negative example in the oracle lane.
  - Learned on #2866.

- **A taskwait joins direct children and a team barrier drains every bound task.**
  A completed task can still have descendants. Keep its ancestry available to the tied
  scheduler until those descendants complete, and retain the parent's task controls
  independently of the worker that executes a child.
  - Learned on #2829.

- **A worksharing-private object is firstprivate by default in a nested task.**
  Use a predeclared index and explicit private list item to distinguish the worksharing
  environment from the enclosing parallel scope. Include the implicit worksharing barrier
  of a one-thread reduction, which must still finish the team's tasks.
  - Learned on #2829.

- **Partial unroll changes the units worksharing assigns to threads.** Check rank ownership
  with a unit static chunk, then check both the values and visit count of the original iterations
  across a partial final group.
  - Learned on #2836.

- **Initialize loop transformation controls before lowering.** Keep the optional parse result
  local to validation and copy a successful result into controls with a defined default factor.
  Check GCC 16 Release as well as the development build. Optimization can produce warnings about
  optional payload reads and the development build disables `-Wmaybe-uninitialized`.
  - Learned on #3183.

- **Widen canonical loop controls after evaluating the written arithmetic.** Preserve signed
  `int` division when computing the source start or bound. Check a negative start, a range
  that becomes empty after division, and a captured variable used only in the initializer.
  - Learned on #2837.

- **A taskgroup owns transitive members of its binding team.** Record membership at
  submission and preserve the group until all those tasks finish. In the test, read
  group effects immediately after group exit and unrelated task effects after the team join.
  - Learned on #2840.

- **Dependence locators identify storage.** Check a scalar and a C++ reference to it
  in both lookup directions. Include a one-worker taskgroup whose member waits for an
  earlier sibling generated before the group.
  - Learned on #2842.

- **Pin the configured OpenMP version when probing legacy reductions.** The C++ subtraction
  reduction had a zero identity and an addition combiner in OpenMP 5.2. Compiler defaults can
  keep that deprecated identifier after the selected OpenMP version removes it. Check both
  clause acceptance and the sign of the combined private values.
  - Learned on #2879.

- **An unmarked first OpenMP section belongs to the distribution.** Count it in the same
  lexical order as each marked sequence. Exercise fewer workers than sequences to catch
  a skipped sequence or a sequence that accidentally runs on every worker. Check barrier
  visibility and `nowait` progress independently of the implementation's choice of worker.
  - Learned on #2880.

- **Count OpenMP taskloop tasks independently of worker identities.** Several logical tasks
  can execute on the same worker. Use a firstprivate counter reset by each task, and verify
  descendants immediately after the implicit taskgroup before a surrounding team join can
  complete them.
  - Learned on #2883.

- **A C-style cast can select object pointer reinterpretation.** For array pointers,
  round-trip through an equally aligned non-array object pointer before accessing the
  array. Check named `static_cast` separately so the cast-notation fallback stays
  confined to that syntax.
  - Learned on #2888.

- **Collapse only the associated loop dimensions.** A third loop can carry a serial
  recurrence even when the surrounding rectangle is workshared. Check both the flattened
  visits and the sequential induction values when either dimension has no iterations.
  - Learned on #2886.

- **One implicit task can execute several OpenMP sections.** Check the values it sees
  across its assigned sequences, then check the enclosing variable after the construct.
  A nested task can be the only statement using a firstprivate item, so include its
  implicit captures when finding copies to initialize.
  - Learned on #2901.

- **Serialized parallel regions can differ in task inquiry behavior.** Probe from an
  explicit task on the initial thread, in an inactive team, and in an active team. A
  runtime compatibility inquiry must leave task ownership and lifetime unchanged.
  - Learned on #2902.

- **The last task to finish need not own the last taskloop iteration.** Carry the
  logical end in the worker capture and compare it with the chunk end. Read the
  copied value inside the encountering task immediately after the taskloop.
  - Learned on #2906.

- **Check specified stdout in the upstream OpenMP runner.** An executable can
  exit successfully after printing a stale task value. Pin the expectation to
  the reviewed source digest and repeat the original program at different team
  sizes. [#3318](https://github.com/yrashk/ycxx/issues/3318)

- **An OpenMP requirement can change an unchanged function body.** Include the
  effective atomic default in the pragma's semantic fingerprint. Change only the
  defining header in a resident run and check the resulting IR even when relaxed
  and acquire or release lower to the same processor instructions.
  - Learned on #2908.

- **A combined loop must apply its order clause while parsing the associated body.**
  Test the same nested atomic and runtime inquiry on standalone and combined
  worksharing in every compatibility mode.
  - Learned on #2910.

- **Deferrable OpenMP tasks may still execute on one worker.** Check that a false
  taskloop `if` runs chunks on the encounterer and that a true condition visits every
  iteration. A published scheduler-sensitive witness can pass or fail on the same
  reference runtime without an implementation change.
  - Learned on #2912.

- **Keep Pages rendering when an optional artifact download fails.** The
  checked-in coverage inventory can render while a demo recording or playground
  image is unavailable. Test a failed transfer followed by a successful one and
  verify that the partial archive is removed. [#3340](https://github.com/yrashk/ycxx/issues/3340)

- **Task reduction copies can be reused across generated tasks.** Check the final
  result and when the encounterer can see it. Check the identity in a fresh reduction
  with one generated task and a zero original so the witness also covers runtimes
  that use the original in a serialized context.
  - Learned on #2915.

- **Check an upstream compiler's evidence for OpenMP declarations.** A compiler
  can ignore an unknown pragma and still produce an object or run a program.
  Record the diagnostic or compare the expected output alongside the exit status.
  [#3345](https://github.com/yrashk/ycxx/issues/3345)

- **An OpenMP oracle run takes its worker cap as an argument.** The clean
  runtime environment drops inherited OpenMP settings. Pass
  `--openmp-thread-limit N` and check the recorded cap when comparing unchanged
  cases across cold and resident runs. [#3349](https://github.com/yrashk/ycxx/issues/3349)

- **A predeclared taskloop index becomes private in its associated body.** Expose
  that binding while parsing the body so an inner task captures the iteration value.
  For `lastprivate` distinguish the last visited index from the sequential post-loop
  index and verify the behavior of an empty loop.
  - Learned on #2917.

- **Taskloop granularity tests must distinguish equal and reversed empty bounds.**
  Clang 23.1.7 executes the tested strict-grainsize taskloop with equal bounds and
  aborts when the ascending loop starts above its upper bound. Verify both empty
  shapes independently of the nonempty chunk partition.
  - Learned on #2918.

- **Runtime completion tests alone cannot prove that a taskloop omitted its implicit
  taskgroup.** A runtime may execute every generated task before the encounterer
  proceeds. Inspect the task submission and group references in emitted objects
  and check that editing the clause invalidates resident compilation.
  - Learned on #2919.

- **Combined diagnostics must fit their fixed storage.** When composing OpenMP
  clause lists on a rebased release branch, keep the combined taskloop message
  within the diagnostic type’s 120-byte buffer and rebuild the exact branch.
  Learned on #2917.

- **Task reduction participation matches storage in an enclosing region.** A
  participating task may be generated in a helper through a reference, and a
  descendant may name an ancestor's reduction copy. Resolve the target when
  the task is generated and retain the group through descendant completion.
  - Learned on #2920.

- **File-scope task reduction items have both original and private addresses.**
  Resolve direct access in the participating body to its private address. A
  separate helper naming the object uses its namespace-scope address and the
  runtime finds the enclosing reduction. Test the lifetime of helper-generated
  children at the implicit taskgroup.
  - Learned on #2922.

- **Transparent task order depends on the parent relationship.** Check an
  exporting parent's predecessor relationship before treating an assertion
  about its child's order as an oracle. Preserve both observed exit statuses
  of the pinned V&V cases and keep crashes and timeouts visible.
  - Learned on #3379.

- **Large automatic zero fills need bounded lowering.** Keep the zero fill as
  a stateful region operation through instruction selection so frame storage
  scales with the actual arrays. Check uneven byte tails and replay the original
  V&V case with both arrays at their full size.
  - Learned on #2925.

- **Test compound masked filters independently of plain masked.** Clang 23.1.7
  used rank zero for the tested literal filters on masked taskloop combinations.
  Plain masked and parallel masked selected the requested rank. Keep the
  compatibility rule scoped to the compound taskloop and test completion
  after the implicit taskgroup. [#2927](https://github.com/yrashk/ycxx/issues/2927)

- **Check the object-compilation verdict for prohibited SIMD nesting.** GCC 16.2
  accepts a nested task under `taskloop simd` with `-fsyntax-only` and diagnoses
  it when compiling an object. Keep that diagnostic in the native checks and use
  the unchanged executable witnesses for shared updates and reductions.
  - Learned on #2930.

- **Observe the original SIMD index through an alias.** A predeclared
  induction variable uses private storage during iteration. Check the
  alias within the loop and the published value afterward. Include an
  empty range because Clang 23.1.7 preserves the incoming index there.
  - Learned on #2931.

- **Compare the owner of SIMD index copy-out across worker counts.** Track
  which thread reaches the final logical iteration of a collapsed worksharing
  loop. Check each thread's original indices afterward. Empty combined loops
  need a separate probe because pinned GCC produced an unstable value there.
  - Learned on #2933.

- **Separate explicit SIMD index privacy from its default treatment.** GCC
  keeps the original index when `private` names it explicitly. Pinned Clang
  still publishes the final index for a nonempty loop. Test both modes and
  the empty range alongside ordinary implicit index copy-out.
  - Learned on #2936.

- **Copy taskloop grainsize under the guard that unwraps its body.** GCC's
  optimized build warns when submission reads the body through an optional
  guarded by a separate control node. Save the scalar while the body is present
  and compile the caller at Release optimization. [#3387](https://github.com/yrashk/ycxx/issues/3387)

- **Exercise mutex task readiness alongside exclusion.** Give a ready sibling
  an unrelated locator while two tasks contend for another address. Check
  the input and output dependence edges and the undeferred task path as well
  as the absence of overlapping holders. [#2941](https://github.com/yrashk/ycxx/issues/2941)

- **Preserve reference differences when a test assumes a league size.** The
  pinned Clang reduces the tested league under low outer worker limits. Record
  the resulting V&V verdict by compatibility mode and keep separate checks
  for valid team counts and limits. [#2943](https://github.com/yrashk/ycxx/issues/2943)

- **Check tiled loop order as well as visits.** A stacked transform can visit
  every element and still group tiles in the wrong order. Exercise a partial
  outer grid, unequal tile sizes, and positive strides. [#2956](https://github.com/yrashk/ycxx/issues/2956)

- **Keep new transform oracles scoped by compiler mode.** Register the
  common rectangular flatten examples and check the additional apply forms
  against pinned GCC. Exercise ordered visits and the unroll tail in the
  native fixtures. Preserve the initialized unroll request when composing
  `flatten` with both full and partial unroll forms. [#2964](https://github.com/yrashk/ycxx/issues/2964)

- **Distinguish a generated directive from expanded operands.** A written pragma
  may contain macros that supply its ignored suffix. Project those tokens onto
  the invocation inside the directive, and keep the resulting span non-editable.
  For `_Pragma`, the decoded tokens may only identify the operator or the macro
  that generated it. [#3497](https://github.com/yrashk/ycxx/issues/3497)
- **State the role of each checked object in a contract conflict.** A verified effect record
  can provide a checked definition or record a caller's requirement. Explain each role and tell
  the caller which effect contract to align before rebuilding. [#3501](https://github.com/yrashk/ycxx/issues/3501)

- **A checked array borrow depends on the index that selects the owner.** An unsupported index
  has a different repair from an initializer that does not identify a tracked owner.
  - Do: carry the rejected index span from the tracked projection, distinguish a nonliteral
    index from one outside the array, and verify repaired literal selections. (#3528)

- **Probe active shortfalls alongside serialization.** Clang's strict thread
  request accepts a worker cap of one but reports an unsatisfied request when
  a higher cap leaves the parallel region active. Test both default fatal and
  supplied warning diagnostics. [#3402](https://github.com/yrashk/ycxx/issues/3402)

- **Check the observed order of ordered regions.** Verify the complete index
  sequence from the unchanged ARB example. Exercise skipped iterations and
  dynamic chunks independently because completion outside the ordered block
  also affects progress. [#2985](https://github.com/yrashk/ycxx/issues/2985)
- **Keep warnings separate from errors in tracing.** A successful build can have diagnostics.
  Apply the request's warning policy when rendering a cached result, and carry enabled unpromoted
  warnings to the selected trace event. Reserve error-origin navigation for errors. (#3562)

- **Highlight the type that makes an ownership signature unsupported.** Use the written
  parameter or return type as the primary span. For an indirect callable, explain whether
  the parameter or return type belongs to the callback. Keep the location on the type the
  author wrote when it is spelled through an alias. (#3640)
- **A new lowering path keeps the shared checks.** #3160 returned its virtual-delete node before
  the static type's deallocator lookup, so a private or deleted `operator delete` was accepted.
  Branch to the new node after the checks every path owes, and probe the reject cases against
  GCC and Clang, not only the run case. (#3141)
- **A header-sweep program can hide several bugs behind its first error.** `format` (#3714) needed
  five fixes, each found only once the one before it was fixed: CTAD's initializer-list phase,
  defaults from an earlier declaration, a partial specialization's constraint mapping, an
  enumeration variable template argument and a qualified explicit specialization. Keep one
  fix per branch and PR, and build a throwaway tree with all the branches merged to find the
  next error. To reduce inside libycxx without touching it, copy `deps/libycxx/include` and
  compile against the copy with `-nostdinc++ -isystem <copy>`; a preprocessed `.ii` was too
  slow to reduce. (#3853, #3861, #3862, #3865, #3869)
- **Before building support for a form, look for the path that already handles it elsewhere.**
  A nested list as a constructor argument (`It{*this, last, {}}`) was refused in
  `construct_from_list`, while calls and class template argument deduction already ranked list
  arguments through `braced_argument` and `resolve`'s list sequences. Passing the lists to the
  same machinery, plus [over.best.ics]/4's `X{{…}}` rule, was the whole change (#3718).

- **Read the expanded `#line` number as a decimal digit sequence.**
  Validate each apostrophe against its neighboring decimal digits, then parse
  the entire sequence in base ten and check the directive's range. Keep the
  expanded token for diagnostics and preserve leading-zero decimal values.
  [#3848](https://github.com/yrashk/ycxx/issues/3848)

- **An angle import operand retains its macro argument provenance.** Compare a complete
  forwarded header operand with delimiters supplied by the macro body. Check the imported
  macros as well as the directive tokens, and keep the textual include control. (#3945)

- **Keep inline namespace lookup separate from the exported entity's scope.** A source importer
  needs the inline namespace relationship at the import point, and the function symbol still
  carries the original namespace. Check enclosing and fully qualified lookup, a using-declaration,
  and removal of the inline specifier in a resident build. (#3960)

- **Cross-check printed paragraph markers by PDF position.** A layout text scan
  can mistake left-margin footer numbers for paragraphs and skip a lowercase
  heading such as `void`. Compare marker sequences page by page against PDF
  coordinates and preserve each draft's own raw anchors. (#3913)

- A driver flag can unblock an unchanged compiler test recipe without
  enabling a new warning category. Check alias precedence with both peers
  and verify a real existing warning during cold and resident replay.
  Learned on #3666.

- **Check optimized frontend objects before pushing.** Dev disables
  `-Wmaybe-uninitialized`. Replaying the individual compile commands with
  `-O3 -DNDEBUG` and the warning enabled reproduced release failures in three
  C analysis units. Construct the active expected alternative directly and
  avoid forwarding a second temporary result for a local read. Check all
  changed units even when CI stops at the first one. (#4079)

- **Check ELF data symbols separately from their storage.** A correctly sized
  data section can still have a symbol with `STT_NOTYPE` and a zero extent.
  Check type and size for ordinary BSS, initialized and read-only data, and
  retain undefined and function symbols as controls. (#3548)

- **Keep C bit-field width with the field type in resident record shapes.** A
  width change can invalidate a repeated tag definition even when all byte
  offsets and the total size agree. Publish dense widths for a record with
  bit-fields so the shared layout query retains each field's position in its
  allocation unit. Normalize a plain `int` bit-field using the target and
  compatibility profile before comparing field types (#3664).

- **Give a grouped C callback its own prototype scope.** The nested list still sees earlier
  outer formals that hide file typedefs. Bind the callback's own name after its whole declarator,
  and keep names from the nested list out of the outer parameter table. Form the inner C function
  type before the pointer and retain separate source spans for both lists (#3665).

- A named C struct typedef can supply the pointee of a prototype result before
  the tag is complete. Keep its ordinary-name source occurrence alongside
  the written type while canonicalizing the same nominal pointee for
  compatible redeclarations. Learned on #3662.

- A literal pair of parentheses enclosing only a C function identifier
  leaves the name and type unchanged. Use the identifier as the declaration
  site so conflict diagnostics and their prior notes name the same token
  as the corresponding ungrouped declaration. Learned on #3663.

- **Scope C record typedef lookup to the consuming declarator.** Reuse the canonical record
  pointer in ordinary and grouped prototypes. Keep the typedef occurrence separate from the
  tag occurrence, test earlier parameter hiding, and verify the signature and symbol-free object
  across completion of the same header record. Both use and declaration tokens are available
  in the C frontend result. Trace and editor placement remains under #3417 (#3650).

- **Resolve prototype source references together at a macro invocation.** An expansion can
  contain both a record typedef use and an earlier array-bound parameter reference. Navigate
  only when all references at that physical point agree on one declaration. Place trace and
  editor targets against the current header snapshot (#3509, #3652).

- **A C record result declaration can precede its completion.** Keep the
  written result typedef linked to its declaration and reuse the existing
  nominal type and prototype compatibility policy. Test the same group
  before and after a header completes the record and check that the
  declaration emits no symbol. [#3818](https://github.com/yrashk/ycxx/issues/3818)

- A GNU prototype can interleave `pure` with attributes that have different
  argument grammar. Preserve the written attribute and optional empty
  parentheses in the common AST without turning it into a function type flag.
  Check qualified GNU syntax separately from C23 bracket syntax. Learned on #3657.

- **Trace a GNU attribute whose name is a C keyword.** Preprocessing
  promotes the three GNU const spellings to the qualifier token and clears
  the identifier payload. In the attribute name slot, use the canonical
  spelling and retain the token location. Check the macro use and spelling
  sites and preserve the ordinary function type and object through an edit.
  [#3805](https://github.com/yrashk/ycxx/issues/3805)

- **Measure GNU result warnings with object emission.** A syntax-only probe
  can miss GCC's diagnostic. Check ordinary discard, explicit casts to void,
  used results, and promotion through `-Werror=unused-result`. GNU and standard
  attributes require separate warning rules even when their shared declaration
  representation is suitable for both. (#3812)

- **Qualify a field through the designated object.** A const pointer
  can modify a mutable object, while a pointer to a const structure
  cannot. Reuse the C++ field type calculation and member ordinal for
  C arrow access. Preserve the declaration token for diagnostics.
  Test an insertion before the target field and restore the original
  layout in the same resident session. (#3916, #4020)

- **Start each C member declarator from its shared type and placement.**
  In `Count probes[2], flags, limits[3];` the first bound must affect
  only `probes`. Compare the layout with separate declarations, then
  edit one bound and check the following field offsets. Keep the name
  token for every field so a duplicate can point back to its first
  declaration. [#3837](https://github.com/yrashk/ycxx/issues/3837)

- **Check pointer qualifiers on both sides of a C member-list comma.**
  In `const Octet *const first, byte, *volatile last;` all three
  declarators share `const Octet`. Each star introduces a pointer
  with its own qualifiers and target placement. Check the middle
  scalar's type and offset as well as both pointer types against
  separate declarations. [#3844](https://github.com/yrashk/ycxx/issues/3844)

- **Check GNU C format ordinals against the adjusted prototype.** The
  format string selects a fixed ordinary `char` pointer. The third operand
  selects the first variadic argument or represents a format-only
  `va_list` declaration when zero. Retain each written operand's site in
  the prototype trace without making the annotation part of the function
  type. [#3813](https://github.com/yrashk/ycxx/issues/3813)

- **Use the written `va_list` fact for a GNU format-only prototype.** The
  SysV AMD64 formal adjusts to a pointer and the AArch64 Linux formal
  retains its record type. In both cases the written alias identifies a
  supported variadic cursor. Replay the unmodified library header after
  the plain prototype passes and verify the attribute sites separately.
  [#3867](https://github.com/yrashk/ycxx/issues/3867)

- **Keep a C prototype's name separate from its assembler label.** Glibc's
  redirect concatenates an empty string with the raw symbol name. Transfer
  the joined name and source site to the shared symbol, including when a
  compatible later prototype first supplies it. Test the reference in an
  object and after a resident label edit. [#3784](https://github.com/yrashk/ycxx/issues/3784)

- **Route C extern pointers through ordinary object declarations.** A single
  written star already derives the pointer for supported declarators. The
  semicolon selects a declaration-only object with the canonical pointee
  identity and qualifications. Verify that completing an opaque pointee
  preserves the external name and emits no symbol or relocation, and that
  an incompatible redeclaration still points to the prior header.
  [#3799](https://github.com/yrashk/ycxx/issues/3799)
- In an `extern "C"` block, apply the C++ member function exception
  to the outer function type after building its declarator. Erasing the
  enclosing linkage before parsing also changes callback fields and
  nested parameters. Test both a field and a static method taking that
  callback against independently declared types in specification mode,
  where C and C++ function types are distinct.
  [#4490](https://github.com/yrashk/ycxx/issues/4490)

- **Keep GNU allocation attribute spellings on their prototype.** The
  zero-argument `malloc` form appears between `nothrow` and `nonnull` in real
  libc headers. Publish its written attribute and trace the macro spelling and
  expansion sites. Deallocator arguments and nonpointer results have separate
  peer behavior, and optimizer assumptions require a separate implementation.
  See the [GCC Common Function Attributes manual](https://gcc.gnu.org/onlinedocs/gcc/Common-Function-Attributes.html#index-malloc-function-attribute).
  (#3757)

- **Derive C member pointers from the written record alias.** Lookup supplies
  the existing nominal referent even before completion. Use the same star
  parser and placement as a direct tag, without introducing a tag. Check the
  written alias and each qualifier independently from the canonical type and
  target layout. [#3798](https://github.com/yrashk/ycxx/issues/3798)

- **Check static alignment in both the section and symbol offset.** A symbol at offset
  zero can look aligned even when its section provides only natural alignment. Inspect
  the section guarantee and the symbol offset together, then check the initialized bytes
  and run a linked observer. Change only the included alignment operand to expose stale
  resident placement (#3923).

- **Keep a C object's written alignment separate from its type.** Check
  each typed request and use the strongest to check natural alignment.
  A written zero has no placement effect but remains present when checking
  redeclarations. Publish the supported scalar definition's placement
  through the existing variable alignment, with a measured static limit of
  32 bytes. Keep mixed tentative requests and explicit array alignment
  separate. [#3923](https://github.com/yrashk/ycxx/issues/3923)

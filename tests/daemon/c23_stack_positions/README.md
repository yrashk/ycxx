# Darwin arm64 stack placement probe (#5033)

Run `python3 -B tests/daemon/c23_stack_positions.py` on native Apple silicon to collect eight peer observations. The fixtures use the public stack at function entry with 16-byte SP alignment and no inspection of compiler-generated output. The previous status 62 establishes disagreement only. It supplies no offsets.

## Native recipe

Use macOS arm64, LP64, a native C23 host driver for report.c, and a native Apple arm64 assembler for observer.s. Compile each as its own object. Compile sender.c and receiver.c separately with the same compiler under test as C23 or force C++26 with -x c++. Use strict standard modes, no LTO, both -O0 and -O2. Link these four objects with the matching language driver and run. Record tool versions, architecture, flags, language, source hashes, exit and stdout. Do not inspect generated source, assembly or disassembly. Keep the exact same probe objects when varying the typed compiler. Keep sender and receiver from the same lane when interpreting the consistency exit. For a mixed pair compare independent logs, since disagreement itself is the target observation.

The five assembly caller entry points supply integers in w0–w7 and initialize every 4-byte word of 64 bytes of outgoing stack storage to 64 plus its byte displacement. No parameters are variadic. x29 and x30 are saved outside this area. A typed callee selects one field per invocation. The return tag identifies the word it consumed. A 64-byte window covers even 8-byte integer slots, a rounded-up 8-byte First and a rounded-up 16-byte Last after the register prefix. The ordinary arrays have sizes 4 and 12, alignment 4 and no internal padding. All source values fit int. Only the low 32 bits of an integer argument are used.

In the opposite direction the exact typed callers use the original argument types. The assembly leaf checks only complete 4-byte words in the following conservative windows. The extended signatures append ordinary ints so the same 56-byte scan is safe in all five experiments.

| Key | Leading ints | Remaining arguments | Exact bytes | Additional ints in extended call |
| --- | ---: | --- | ---: | ---: |
| 8 | 8 | First, int, Last, int | 24 | 8 |
| 9 | 9 | First, int, Last, int | 28 | 8 |
| last9 | 9 | Last, int | 20 | 12 |
| last7 | 7 | Last, int | 8 | 12 |
| pair8 | 8 | First, First, int | 12 | 12 |

For last9, compare p9 to last.a[0] to observe the start of the record after a single stack integer. For pair8 compare first.a[0], second.a[0] and end to measure consecutive short records. For last7 the 12-byte Last cannot fit in the single remaining integer register. The scan conservatively subtracts eight bytes from the 16-byte payload even if x7 were used for part of it. The assembly caller sets x7 to 8, so a register-sourced field fails the callee tag check. A successful run requires all three words of Last and end to be observed on the stack by both the callee and extended caller.

These are separate measurements. A high offset in the extended case alone is not a direct observation at that offset for the shorter signature. Do not claim that it is. No assumption about padding at the end of the call area is needed.

The leaf never returns raw stack words. It tests for the seven public sentinel values in the requested family, and returns an ID or zero. Internal ABI padding may be arbitrary. The driver repeats each word with two disjoint families plus an unmatched control. It rejects inconsistent or duplicate matches, unexpected fields and mismatches between directions. No meaning is assigned to unmatched bytes. A zero exit means consistent probes, not that all exact-caller words were observed. Inspect the lines marked no exact caller observation. Do not treat padding-derived matches as conclusive without the reciprocal callee and repeat evidence. Restrict this experiment to these fixed non-HFA signatures and the stated platform. For a probe that avoids even reading possible internal padding, use only the assembly callers with the typed receivers and report callee-only evidence.

## Public reference points

- Apple, Writing ARM64 code for Apple platforms, especially stack arguments, alignment and reserved registers. https://developer.apple.com/documentation/xcode/writing-arm64-code-for-apple-platforms
- Arm AAPCS64, public interface stack constraints and §6.8 argument passing, stages B and C. https://github.com/ARM-software/abi-aa/blob/main/aapcs64/aapcs64.rst
- WG14 N3096 §§6.5.2.2 and 6.7.2.1 for the typed C call and structure representation. The assembly tests the native calling convention outside the language-standard abstract machine.

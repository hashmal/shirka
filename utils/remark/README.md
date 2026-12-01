# Remark

Build Shirka and run the script from the repository root.

```sh
make
./shirka utils/remark/remark.shk < lib/prelude.shk > prelude.md
```

Remark reads one Shirka source stream from stdin and writes one Markdown
fragment to stdout. The shell handles filenames and redirection. Remark never
evaluates the input or follows its `with` instructions. It also works in a
core-only Shirka build (`WITH_RIPPLE=0`).

A contiguous block of full-line `--` comments immediately above a supported
top-level definition documents it. Use a physically blank line to break
attachment, or an empty `--` line to add a paragraph inside the block. Each
line loses the delimiter and at most one following ASCII space. Internal
indentation, fences, stack contracts, and links pass through verbatim. Relative
links will resolve relative to the Markdown file the caller writes.
See [example.shk](example.shk) for a reserve and a postfix operation.

Supported forms are `(=> name) [body]`, `[body] => name`,
`(-> name) literal`, and `literal -> name`. Reserve literals can be numbers,
characters, strings, quoted symbols, or lists. Named dotted paths are supported.
Receiver-relative names, nested definitions, and computed initializers are
outside the supported subset. Recognizable documented instances produce
diagnostics on stderr. Remark does not infer a definition from an arbitrary
sequence of instructions. Comments after a prefix header and trailing comments
are implementation commentary.

Entries retain source order, including repeated names. Each heading uses a
Markdown code span and identifies the original definition by 1-based line and
byte column in stdin. There is no filename or renderer-specific anchor.
CRLF comments use LF in the output, and UTF-8 comment bytes pass through.

The scanner shares the real parser's atom reader and validates the whole
source before emitting Markdown. Invalid or incomplete input, NUL bytes, and
nesting beyond 256 groups fail with a nonzero exit status and empty stdout.
Unsupported documented forms are warnings. This filter has no separate lint
mode or module index.

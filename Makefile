CFLAGS+=-std=c99 -pedantic -Wall -Wextra -Wdeclaration-after-statement

# The default interpreter can run ripple.shk; use WITH_RIPPLE=0 for the core only.
WITH_RIPPLE ?= 1
READLINE_PREFIX ?= $(firstword $(wildcard /opt/homebrew/opt/readline /usr/local/opt/readline))
RIPPLE_CPPFLAGS ?= $(if $(READLINE_PREFIX),-I$(READLINE_PREFIX)/include)
RIPPLE_LIBS ?= $(if $(READLINE_PREFIX),-L$(READLINE_PREFIX)/lib) -lreadline -lm
SHIRKA_LIBS = -lm
ifeq ($(WITH_RIPPLE),1)
SHIRKA_RIPPLE = utils/ripple/ripple.c utils/ripple/terminal.c
SHIRKA_CPPFLAGS = -DSK_RIPPLE $(RIPPLE_CPPFLAGS)
SHIRKA_LIBS = $(RIPPLE_LIBS)
endif

shirka: Makefile
env.o: env.c intrinsics.c shirka.h hashmap.h
objects.o: objects.c shirka.h
scope.o: scope.c shirka.h hashmap.h
hashmap.o: hashmap.c hashmap.h shirka.h
parser.o: parser.c shirka.h

shirka: shirka.c shirka.h env.o objects.o parser.o scope.o hashmap.o intrinsics.c utils/remark/source.c $(SHIRKA_RIPPLE) utils/ripple/ripple.h
	$(CC) $(CFLAGS) $(SHIRKA_CPPFLAGS) -o shirka shirka.c env.o objects.o parser.o scope.o hashmap.o utils/remark/source.c $(SHIRKA_RIPPLE) $(SHIRKA_LIBS)

.PHONY: clean test test-reclamation test-harness

clean:
	rm -f *.o
	rm -f shirka utils/ripple/ripple

test: shirka test-input test-harness test-hashmap test-lexical-no-tail test-remark
	./shirka test/parser.shk
	./shirka test/operations.shk
	./shirka test/ansi.shk
	./shirka test/ripple-highlight.shk
	./shirka test/lexical.shk
	./shirka test/stack-fields.shk

.PHONY: test-remark
test-remark: shirka
	@set -e; \
	build_dir=$$(mktemp -d); \
	trap 'rm -rf "$$build_dir"' 0; \
	./shirka utils/remark/remark.shk < test/fixtures/remark.shk > "$$build_dir/out" 2> "$$build_dir/err"; \
	diff -u test/fixtures/remark.md "$$build_dir/out"; \
	diff -u test/fixtures/remark.err "$$build_dir/err"; \
	printf '%s\r\n' '-- Café' '(-> x) 1' | ./shirka utils/remark/remark.shk > "$$build_dir/out"; \
	printf '## `x`\n\nreserve · stdin:2:1\n\nCafé\n\n' | diff -u - "$$build_dir/out"; \
	for source in '[ : ]' '(=> pending)' '\000'; do \
		if printf '%b\n' "-- Early" "1 -> early" "$$source" | \
			./shirka utils/remark/remark.shk > "$$build_dir/out" 2> "$$build_dir/err"; then exit 1; fi; \
		test ! -s "$$build_dir/out"; \
		test -s "$$build_dir/err"; \
	done; \
	awk 'BEGIN { for (i = 0; i < 257; i++) printf "["; for (i = 0; i < 257; i++) printf "]" }' > "$$build_dir/deep"; \
	if ./shirka utils/remark/remark.shk < "$$build_dir/deep" > "$$build_dir/out" 2> "$$build_dir/err"; then exit 1; fi; \
	test ! -s "$$build_dir/out"; \
	test -s "$$build_dir/err"

.PHONY: test-input
test-input: env.o objects.o parser.o scope.o hashmap.o
	@set -e; \
	build_dir=$$(mktemp -d); \
	trap 'rm -rf "$$build_dir"' 0; \
	$(CC) $(CFLAGS) -I. test/input.c env.o objects.o parser.o scope.o hashmap.o \
		-lm -o "$$build_dir/test"; \
	"$$build_dir/test"

.PHONY: test-lexical-no-tail
test-lexical-no-tail:
	@set -e; \
	build_dir=$$(mktemp -d); \
	trap 'rm -rf "$$build_dir"' 0; \
	$(CC) $(CFLAGS) -DSK_NO_TAIL -I. shirka.c env.c objects.c parser.c \
		scope.c hashmap.c utils/remark/source.c -lm -o "$$build_dir/shirka"; \
	"$$build_dir/shirka" test/lexical.shk; \
	"$$build_dir/shirka" test/stack-fields.shk

.PHONY: test-hashmap
test-hashmap: env.o objects.o parser.o scope.o hashmap.o
	@set -e; \
	build_dir=$$(mktemp -d); \
	trap 'rm -rf "$$build_dir"' 0; \
	$(CC) $(CFLAGS) -I. -include test/hashmap-alloc.h \
		-Dmalloc=skH_test_alloc -Dfree=skH_test_free \
		-c hashmap.c -o "$$build_dir/hashmap.o"; \
	$(CC) $(CFLAGS) -I. test/hashmap.c "$$build_dir/hashmap.o" \
		env.o objects.o parser.o scope.o -lm -o "$$build_dir/test"; \
	"$$build_dir/test"

# Count allocations independently of the Shirka test framework.
test-reclamation:
	@set -e; \
	build_dir=$$(mktemp -d); \
	trap 'rm -rf "$$build_dir"' 0; \
	for source in env objects parser scope hashmap; do \
		$(CC) $(CFLAGS) -I. -include test/reclamation.h \
			-Dmalloc=sk_test_alloc -Dfree=sk_test_free \
			-c $$source.c -o "$$build_dir/$$source.o"; \
	done; \
	$(CC) $(CFLAGS) -I. test/reclamation.c "$$build_dir/"*.o \
		-lm -o "$$build_dir/test"; \
	"$$build_dir/test"

# Verify exit status and diagnostics independently of Shirka assertions.
test-harness: shirka
	@set -e; \
	build_dir=$$(mktemp -d); \
	trap 'rm -rf "$$build_dir"' 0; \
	$(CC) $(CFLAGS) test/harness.c -o "$$build_dir/test"; \
	"$$build_dir/test"

# Compatibility launcher; the implementation is the ordinary root script.
.PHONY: ripple
ripple: shirka utils/ripple/ripple

utils/ripple/ripple: Makefile
	@printf '%s\n' '#!/bin/sh' 'cd "$$(dirname "$$0")/../.." || exit 1' 'exec ./shirka ripple.shk' > $@
	chmod +x $@

.PHONY: test-ripple test-ripple-reclamation
test-ripple: ripple test-ripple-reclamation
	@set -e; \
	build_dir=$$(mktemp -d); \
	trap 'rm -rf "$$build_dir"' 0; \
	$(CC) $(CFLAGS) -I. utils/ripple/test.c env.o objects.o parser.o scope.o hashmap.o \
		-lm -lutil -o "$$build_dir/test"; \
	"$$build_dir/test"

# Use the real controller and host with a deterministic terminal substitute.
test-ripple-reclamation:
	@set -e; \
	build_dir=$$(mktemp -d); \
	trap 'rm -rf "$$build_dir"' 0; \
	for source in env objects parser scope hashmap; do \
		$(CC) $(CFLAGS) -I. -include test/reclamation.h \
			-Dmalloc=sk_test_alloc -Dfree=sk_test_free \
			-c $$source.c -o "$$build_dir/$$source.o"; \
	done; \
	$(CC) $(CFLAGS) -c utils/ripple/ripple.c -o "$$build_dir/ripple.o"; \
	$(CC) $(CFLAGS) -c utils/remark/source.c -o "$$build_dir/source.o"; \
	$(CC) $(CFLAGS) -DSK_RIPPLE -Dmain=shirka_main \
		-c shirka.c -o "$$build_dir/shirka.o"; \
	$(CC) $(CFLAGS) -I. utils/ripple/reclamation.c "$$build_dir/"*.o \
		-lm -o "$$build_dir/test"; \
	if ! "$$build_dir/test" > "$$build_dir/result" 2>&1; then \
		cat "$$build_dir/result"; exit 1; \
	fi; \
	tail -n 1 "$$build_dir/result"

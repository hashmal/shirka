/* Copyright (c) 2013, Jeremy Pinat. */

#ifndef SHIRKA_H
#define SHIRKA_H

/*
 * Definitions
 * -----------
 *
 * object:      A runtime entity.
 * operation:   A unit of computation possibly manipulating objects on the
 *              stack and/or triggering side effects. Equivalent to
 *              "functions" in some languages.
 * context:     A set of objects accessible through names at a given point.
 * stack        ...
 * environment: ...
 *
 * Naming conventions
 * ------------------
 *
 * All exported names begin with `sk'.
 *
 * - skO for names related to objects
 * - skE for names related to environments
 * - skH for symbol hash tables
 * - skL for reference-counted lexical dictionary snapshots
 */

#include <stdio.h>
#include <setjmp.h>
#include <signal.h>

#ifndef SK_NO_TAIL
#define SK_O_TAIL
#endif

#define SYMBOL_MAX_LENGTH 256

#define FATAL(...) do {                                                      \
	fprintf (stderr, __VA_ARGS__);                                       \
	exit(EXIT_FAILURE);                                                  \
} while (0)

typedef struct symbol   symbol;
typedef struct skO      skO;
typedef struct skE      skE;
typedef struct context  context;
typedef struct skH skH;
typedef struct skH_binding skH_binding;
typedef struct skL skL;
typedef struct execution execution;

struct symbol {
	char   name[SYMBOL_MAX_LENGTH];
	symbol *next;
};

typedef enum {
	SKO_NUMBER,
	SKO_BOOLEAN,
	SKO_CHARACTER,
	SKO_QSYMBOL,
	SKO_SYMBOL,
	SKO_LIST
} skO_t;

struct skO {
	skO   *next;
	skL   *scope;   /* Captured dictionary; lists only. */
	symbol *self;   /* Named operation recursion; no owning back-reference. */
	int literal;   /* Parsed list instruction, not an inserted list value. */
	skO_t tag;
	union {
		double number;
		int    boolean;
		char   character;
		symbol *sym;
		skO    *list;
	} data;
};

struct skE {
	skO     *stack;
	context *scope;
	context *scope_base; /* Borrowed scopes begin here; NULL for a root environment. */
	execution *execution;
	volatile sig_atomic_t *interrupt; /* Optional cooperative cancellation flag. */
	jmp_buf jmp;
};

typedef skO *(skE_natOp)(skE*);

struct skL {
	size_t references;
	skH *map;
	skL *ancestor;
};

struct context {
	context *parent; /* Execution cleanup chain, never name lookup. */
	skL *bindings;
};

skL *skL_new (skL *ancestor);
skL *skL_retain (skL *scope);
void skL_free (skL *scope);
void skL_write (skL **scope);
void skO_capture (skO *list, skL *scope);

/*////////////////////////////////////////////////////////////////////////////
//                                 OBJECTS                                  //
////////////////////////////////////////////////////////////////////////////*/

/*
 * Allocate memory for objects and initialize them.
 */
skO *skO_number_new        (double d);
skO *skO_boolean_new       (int b);
skO *skO_character_new     (char c);
skO *skO_quoted_symbol_new (char *a);
skO *skO_symbol_new        (char *a);
skO *skO_list_new          (void);

/*
 * Parse a string.
 */
skO *skO_parse (char **next, jmp_buf jmp, char *delim);

/* A failed or incomplete read leaves result NULL and releases partial output. */
enum { SK_PARSE_OK, SK_PARSE_ERROR, SK_PARSE_MORE };

/* Read an atom without desugaring binding syntax or skipping leading trivia.
 * A binding returns its quoted name and sets bind to '=', '-' or '<'. */
skO *skP_atom (char **next, jmp_buf error, char *bind);
int skO_read (char *source, skO **result);

/* Bounded, non-consuming inspection. Truncation is marked with an ellipsis. */
void skO_inspect (skO *obj, char *buffer, size_t size, unsigned depth);

/*
 * Parse a file. Loading and syntax errors jump to the environment handler.
 */
skO *skO_loadParse (skE *env, char *path);

/*
 * Perform a deep copy of `obj'. Object referenced in the `next' field of the
 * struct is NOT copied but set to `NULL' in the copy.
 */
skO *skO_clone (skO *obj);

/*
 * Release `obj' from memory. If the object is a composite, child objects are
 * also released. Object referenced in the `next' field of the struct is NOT
 * released.
 */
void skO_free (skO *obj);

/*
 * Check if `obj' is tagged with `type'.
 * Halt execution of the program if the check fails.
 */
void skO_checkType (skO *obj, skO_t type);

/* Return the printable name of an object type. */
const char *skO_typeName (skO_t type);

/*
 * Insert `obj' after the last member of `list'. Can also be used to join two
 * lists.
 */
void sk_list_append (skO *list, skO *obj);

/*////////////////////////////////////////////////////////////////////////////
//                               ENVIRONMENTS                               //
////////////////////////////////////////////////////////////////////////////*/

/* Allocate and initialize a new environment. */
skE *skE_new          (void);
void skE_init         (skE *env);

/* Release owned stack values, pending execution, and scopes up to scope_base. */
void skE_free         (skE *env);

/* Discard pending execution and scopes above stop; preserve stack and stop. */
void skE_unwind       (skE *env, context *stop);

/* Borrow a binding without copying or executing it. Relative paths validate
 * the stack receiver; the result follows dictionary borrowing rules. */
const skH_binding *skE_lookup (skE *env, symbol *key);

/* Define or undefine named entities in the current scope. */
void skE_defNative    (skE *env, char *name, skE_natOp *native);
void skE_defObject    (skE *env, skO *sym, skO *obj);
void skE_defOperation (skE *env, skO *sym, skO *obj);
void skE_undef        (skE *env, skO *sym);

/* Go in and out of scope. */
void skE_scopePush    (skE *env);
void skE_scopePop     (skE *env);

/* Report a runtime error and jump to the environment's error handler. */
void skE_error        (skE *env, const char *format, ...);
void skE_checkType    (skE *env, skO *obj, skO_t type);

/* Inspect without removing an object. Depth zero is the top of the stack.
 * The returned object remains owned by the stack. */
skO *skE_stackPeek    (skE *env, size_t depth);

/* Push and pop objects to/from the stack. */
void skE_stackPush    (skE *env, skO *obj);
skO *skE_stackPop     (skE *env);

/* Execute objects in an environment. Both calls consume their object argument. */
void skE_call         (skE *env, skO *sym);
void skE_execList     (skE *env, skO *list, int scoping);

#endif

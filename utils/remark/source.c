#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../../shirka.h"

#define MAX_DEPTH 256

struct token {
	const char *start, *doc, *line_start;
	size_t line, next;
	unsigned depth;
	char kind;
	symbol *name;
	int prefixed;
};

struct source {
	char *cursor;
	const char *line_start;
	size_t line, count, capacity;
	struct token *tokens;
};

static void advance (struct source *src, const char *end)
{
	while (src->cursor < end)
		if (*src->cursor++ == '\n') {
			src->line++;
			src->line_start = src->cursor;
		}
}

static int full_line (const struct source *src)
{
	const char *p;

	for (p = src->line_start; p < src->cursor; p++)
		if (!isspace((unsigned char)*p))
			return 0;
	return 1;
}

/* Find adjacent comment-only lines without changing their bytes. */
static const char *trivia (struct source *src)
{
	const char *doc = NULL;
	const char *end;
	size_t last = 0;

	while (*src->cursor) {
		if (isspace((unsigned char)*src->cursor)) {
			advance(src, src->cursor + 1);
		} else if (src->cursor[0] == '-' && src->cursor[1] == '-') {
			if (full_line(src)) {
				if (!doc || src->line != last + 1)
					doc = src->cursor;
				last = src->line;
			}
			end = src->cursor + strcspn(src->cursor, "\n");
			advance(src, end);
		} else {
			break;
		}
	}
	return doc && src->line == last + 1 ? doc : NULL;
}

static int atom (struct source *src, struct token *tok)
{
	char *end = src->cursor;
	char bind;
	jmp_buf error;
	skO *obj;

	if (setjmp(error))
		return 0;
	obj = skP_atom(&end, error, &bind);
	if (!obj)
		return 0;
	tok->kind = bind ? bind : obj->tag == SKO_SYMBOL ? 's' : 'v';
	if (bind)
		tok->name = obj->data.sym;
	skO_free(obj);
	advance(src, end);
	return 1;
}

static int scan (struct source *src, unsigned depth, char close)
{
	const char *doc;
	struct token *tokens;
	size_t i, capacity;
	char c;

	while (1) {
		doc = trivia(src);
		c = *src->cursor;
		if (c == close) {
			if (c)
				advance(src, src->cursor + 1);
			return 1;
		}
		if (!c || c == ']' || c == ')')
			return 0;
		if (src->count == src->capacity) {
			if (src->capacity > SIZE_MAX / sizeof(*tokens) / 2)
				return 0;
			capacity = src->capacity ? src->capacity * 2 : 128;
			tokens = realloc(src->tokens, capacity * sizeof(*tokens));
			if (!tokens)
				return 0;
			src->tokens = tokens;
			src->capacity = capacity;
		}
		i = src->count++;
		src->tokens[i] = (struct token){
			src->cursor, doc, src->line_start, src->line, 0, depth, c, NULL, 0
		};
		if (c == '(' || c == '[') {
			if (depth == MAX_DEPTH)
				return 0;
			advance(src, src->cursor + 1);
			if (!scan(src, depth + 1, c == '(' ? ')' : ']'))
				return 0;
		} else if (!atom(src, &src->tokens[i])) {
			return 0;
		}
		src->tokens[i].next = src->count;
	}
}

static void append (skO ***tail, skO *value)
{
	**tail = value;
	*tail = &value->next;
}

static skO *string (const char *bytes, size_t length)
{
	skO *text = skO_list_new();
	skO **tail = &text->data.list;
	size_t i;

	for (i = 0; i < length; i++)
		append(&tail, skO_character_new(bytes[i]));
	return text;
}

static skO *comment (const struct token *tok)
{
	skO *text = skO_list_new();
	skO **tail = &text->data.list;
	const char *p = tok->doc;
	const char *end, *next;

	while (p < tok->line_start) {
		while (*p != '-')
			p++;
		p += 2;
		if (*p == ' ')
			p++;
		next = strchr(p, '\n') + 1;
		end = next - 1;
		if (end > p && end[-1] == '\r')
			end--;
		while (p < end)
			append(&tail, skO_character_new(*p++));
		append(&tail, skO_character_new('\n'));
		p = next;
	}
	return text;
}

static size_t column (const struct token *tok)
{
	return (size_t)(tok->start - tok->line_start) + 1;
}

static int declaration (const struct token *tok)
{
	return tok->kind == '=' || tok->kind == '-';
}

static int contains_binding (const struct token *tokens, size_t i, size_t end)
{
	for (; i < end; i = tokens[i].next)
		if (declaration(&tokens[i]))
			return 1;
	return 0;
}

static skO *entries (struct source *src)
{
	skO *result = skO_list_new(), *entry;
	skO **tail = &result->data.list, **fields;
	struct token *tok, *next, *binding, *value;
	size_t i;

	for (i = 0; i < src->count; i++) {
		tok = &src->tokens[i];
		next = &src->tokens[tok->next];
		if (tok->next == src->count || next->depth != tok->depth)
			next = NULL;
		binding = NULL;
		value = NULL;
		if (tok->kind == '(' && next) {
			/* Prefix syntax owns the next atom even when the header is unsupported. */
			next->prefixed = 1;
			if (tok->next == i + 2 && declaration(tok + 1)) {
				binding = tok + 1;
				value = next;
			} else if (contains_binding(src->tokens, i + 1, tok->next) ||
				(next->next < src->count && declaration(&src->tokens[next->next]) &&
				 src->tokens[next->next].depth == tok->depth)) {
				if (tok->doc)
					fprintf(stderr, "remark:%zu:%zu: unsupported documented prefix\n",
						tok->line, column(tok));
			}
		} else if (next && declaration(next) && !declaration(tok) &&
			tok->kind != '<' && !tok->prefixed) {
			binding = next;
			value = tok;
		}
		if (!binding || !tok->doc)
			continue;
		if (tok->depth || binding->name->name[0] == '.' ||
			(value->kind != '[' && (binding->kind != '-' || value->kind != 'v'))) {
			fprintf(stderr, "remark:%zu:%zu: unsupported documented definition\n",
				tok->line, column(tok));
			continue;
		}
		entry = skO_list_new();
		fields = &entry->data.list;
		append(&fields, skO_quoted_symbol_new(binding->kind == '=' ? "operation" : "reserve"));
		append(&fields, string(binding->name->name, strlen(binding->name->name)));
		append(&fields, skO_number_new((double)tok->line));
		append(&fields, skO_number_new((double)column(tok)));
		append(&fields, comment(tok));
		append(&tail, entry);
	}
	return result;
}

static char *read_source (skE *env)
{
	size_t size = 0, capacity = 4096, count;
	char *buffer = malloc(capacity), *larger;

	while (buffer) {
		count = fread(buffer + size, 1, capacity - size - 1, stdin);
		if (memchr(buffer + size, 0, count)) {
			free(buffer);
			skE_error(env, "remark: NUL byte in source");
			return NULL;
		}
		if (ferror(stdin))
			break;
		size += count;
		if (feof(stdin)) {
			buffer[size] = 0;
			return buffer;
		}
		if (capacity > SIZE_MAX / 2)
			break;
		capacity *= 2;
		larger = realloc(buffer, capacity);
		if (!larger)
			break;
		buffer = larger;
	}
	free(buffer);
	return NULL;
}

/* -- Entries; validate the complete input before publishing any entries. */
static skO *extract (skE *env)
{
	struct source src = {0};
	char *input = read_source(env);
	skO *ast, *result = NULL;

	if (!input)
		skE_error(env, "remark: could not read source from stdin");
	src.cursor = input;
	src.line_start = input;
	src.line = 1;
	if (scan(&src, 0, 0) && skO_read(input, &ast) == SK_PARSE_OK) {
		skO_free(ast);
		result = entries(&src);
	}
	free(src.tokens);
	free(input);
	if (!result)
		skE_error(env, "remark:%zu: invalid, incomplete, or excessively nested source", src.line);
	skE_stackPush(env, result);
	return NULL;
}

void remark_register (skE *env)
{
	skE_defNative(env, "remark/read", extract);
}

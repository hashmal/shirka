/* Copyright (c) 2013, Jeremy Pinat. */

#include <stdlib.h>
#include <stdio.h>

#include "shirka.h"
void remark_register (skE *env);
#ifdef SK_RIPPLE
#include "utils/ripple/ripple.h"
#endif

int main (int argc, char const *argv[])
{
	skO *ast;
	skE *env = skE_new();
	skE_init(env);

	if (setjmp(env->jmp)) {
#ifdef SK_RIPPLE
		ripple_free();
#endif
		skE_free(env);
		return EXIT_FAILURE;
	}

	if (argc != 2) {
		puts("Wrong number of command line arguments.");
		skE_free(env);
		return EXIT_FAILURE;
	}

#ifdef SK_RIPPLE
	ripple_register(env);
#endif
	remark_register(env);
	ast = skO_loadParse(env, "lib/prelude.shk");
	skE_execList(env, ast, 0);

	ast = skO_loadParse(env, (char *)argv[1]);
	skE_execList(env, ast, 1);

	if (env->stack)
		printf("WARNING! Stack non empty upon exit.\n");

#ifdef SK_RIPPLE
	ripple_free();
#endif
	skE_free(env);
	return 0;
}

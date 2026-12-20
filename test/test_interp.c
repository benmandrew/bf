#include "test_interp.h"

#include <stdio.h>
#include <stdlib.h>

#include "../src/interp.h"
#include "../src/ir.h"

#define NOFD -1

START_TEST(test_inc_and_dp) {
        struct program p = string_to_program("++>+++><");
        struct context_t ctx = init_context(p);
        ck_assert_int_eq(ctx.data[0], 0);
        int result = interp(&ctx, NOFD, NOFD, false);
        ck_assert_int_eq(ctx.data[0], 2);
        ck_assert_int_eq(result, 0);
        while (!interp(&ctx, NOFD, NOFD, false)) {
        };
        char *str = context_to_string(&ctx);
        ck_assert_str_eq(str, "---\n"
                              "    ++>+++><\n"
                              "PC:         ^\n"
                              "    2 3 0 \n"
                              "DP:   ^\n");
        free(str);
        free(p.cmds);
}
END_TEST

START_TEST(test_loop) {
        // Multiply 3 by 5
        struct program p = string_to_program("+++[>+++++<-]>");
        struct context_t ctx = init_context(p);
        while (!interp(&ctx, NOFD, NOFD, false)) {
        };
        char *str = context_to_string(&ctx);
        ck_assert_str_eq(str, "---\n"
                              "    +++[>+++++<-]>\n"
                              "PC:               ^\n"
                              "    0 15 \n"
                              "DP:   ^\n");
        free(str);
        free(p.cmds);
}
END_TEST

START_TEST(test_nested_loop) {
        struct program p = string_to_program("++[>++[>++<-]<-]");
        struct context_t ctx = init_context(p);
        while (!interp(&ctx, NOFD, NOFD, false)) {
        };
        char *str = context_to_string(&ctx);
        ck_assert_str_eq(str, "---\n"
                              "    ++[>++[>++<-]<-]\n"
                              "PC:                 ^\n"
                              "    0 0 8 \n"
                              "DP: ^\n");
        free(str);
        free(p.cmds);
}
END_TEST

// Run a program for at most `steps` steps and return the last status.
static int run(struct context_t *ctx, struct program p, int steps) {
        int status = 0;
        *ctx = init_context(p);
        while (!status && steps-- > 0) {
                status = interp(ctx, NOFD, NOFD, false);
        }
        return status;
}

// Programs for which optimising must change nothing but the number of steps,
// with the status each ends with.
static const struct {
        char *source;
        int status;
} unchanged[] = {
    // The loop never runs, so its targets off the tape do not matter.
    {"[-<+>]", 1},
    {"[<+>-]", 1},
    // The loop runs, and its target is off the tape.
    {"+[-<+>]", -1},
    // The pointer leaves the tape and comes back.
    {"<>", -1},
    {"><", 1},
    {"+[-<>]", -1},
    {"+[->+<<>]", -1},
    {">+[-<+>]", 1},
    // An even step never takes an odd cell to zero.
    {"+[--]", 0},
    {"++[--]", 1},
    {"+[+++]", 1},
};

START_TEST(test_optimising_changes_nothing) {
        static struct context_t plain, optimised;
        struct program p = string_to_program(unchanged[_i].source);
        struct program q = string_to_program(unchanged[_i].source);
        optimise_program(&q);
        ck_assert_int_eq(run(&plain, p, 10000), unchanged[_i].status);
        ck_assert_int_eq(run(&optimised, q, 10000), unchanged[_i].status);
        if (unchanged[_i].status == 1) {
                ck_assert_uint_eq(optimised.dp, plain.dp);
                ck_assert_mem_eq(optimised.data, plain.data, DATA_SIZE);
        }
        free(p.cmds);
        free(q.cmds);
}
END_TEST

TCase *interp_cases(void) {
        TCase *tc_core;
        tc_core = tcase_create("Interp");
        tcase_add_test(tc_core, test_inc_and_dp);
        tcase_add_test(tc_core, test_loop);
        tcase_add_test(tc_core, test_nested_loop);
        tcase_add_loop_test(tc_core, test_optimising_changes_nothing, 0,
                            sizeof(unchanged) / sizeof(unchanged[0]));
        return tc_core;
}

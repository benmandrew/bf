#include "test_ir.h"

#include <check.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/ir.h"
#include "../src/read.h"

START_TEST(test_to_and_from_string_no_loops) {
        char *program_string = "+.>++-.<";
        struct program p = string_to_program(program_string);
        ck_assert_uint_eq(p.cmds[0].value.simple_count, 1);
        ck_assert_uint_eq(p.cmds[1].value.simple_count, 1);
        ck_assert_uint_eq(p.cmds[2].value.simple_count, 1);
        ck_assert_uint_eq(p.cmds[3].value.simple_count, 2);
        ck_assert_uint_eq(p.cmds[4].value.simple_count, 1);
        ck_assert_uint_eq(p.cmds[5].value.simple_count, 1);
        ck_assert_uint_eq(p.cmds[6].value.simple_count, 1);
        char *ret = program_to_string(&p);
        ck_assert_str_eq(ret, program_string);
        free(ret);
        free(p.cmds);
}
END_TEST

START_TEST(test_to_and_from_string_with_loops) {
        char *program_string = "++[>++<-]";
        struct program p = string_to_program(program_string);
        char *ret = program_to_string(&p);
        ck_assert_str_eq(ret, program_string);
        free(ret);
        free(p.cmds);
        program_string = "+++[>+++++<-]>";
        p = string_to_program(program_string);
        ck_assert_uint_eq(p.cmds[0].value.simple_count, 3);
        ck_assert_uint_eq(p.cmds[2].value.simple_count, 1);
        ck_assert_uint_eq(p.cmds[3].value.simple_count, 5);
        ck_assert_uint_eq(p.cmds[4].value.simple_count, 1);
        ck_assert_uint_eq(p.cmds[5].value.simple_count, 1);
        ck_assert_uint_eq(p.cmds[7].value.simple_count, 1);
        ret = program_to_string(&p);
        ck_assert_str_eq(ret, program_string);
        free(ret);
        free(p.cmds);
}
END_TEST

START_TEST(test_to_and_from_string_with_nested_loops) {
        char *program_string = "++[>++[>++<-]<-]";
        struct program p = string_to_program(program_string);
        char *ret = program_to_string(&p);
        ck_assert_str_eq(ret, program_string);
        free(ret);
        free(p.cmds);
}
END_TEST

START_TEST(test_deeply_nested_loops) {
        enum { DEPTH = 1000 };
        char source[2 * DEPTH + 1];
        memset(source, '[', DEPTH);
        memset(source + DEPTH, ']', DEPTH);
        source[2 * DEPTH] = '\0';
        struct program p = string_to_program(source);
        ck_assert_uint_eq(p.length, 2 * DEPTH);
        for (size_t i = 0; i < p.length; i++) {
                ck_assert_uint_eq(p.cmds[i].value.jump_index,
                                  2 * DEPTH - 1 - i);
        }
        free(p.cmds);
}
END_TEST

// Write `source` to a stream and read it back as bfc reads stdin.
static struct ReadReturn read_back(const char *source, size_t length) {
        FILE *stream = tmpfile();
        ck_assert_ptr_nonnull(stream);
        ck_assert_uint_eq(fwrite(source, 1, length, stream), length);
        rewind(stream);
        struct ReadReturn result = read_stream(stream);
        fclose(stream);
        return result;
}

START_TEST(test_read_stream_any_length) {
        // Either side of the first buffer's size, and well past it.
        static const size_t lengths[] = {0, 1, 8190, 8191, 8192, 8193, 100000};
        size_t length = lengths[_i];
        char *source = malloc(length + 1);
        memset(source, '+', length);
        source[length] = '\0';
        struct ReadReturn result = read_back(source, length);
        ck_assert_int_eq(result.type, OK);
        ck_assert_str_eq(result.value.program_str, source);
        free(result.value.program_str);
        free(source);
}
END_TEST

START_TEST(test_read_stream_checks_brackets) {
        struct ReadReturn result = read_back("a comment + [-]", 15);
        ck_assert_int_eq(result.type, OK);
        ck_assert_str_eq(result.value.program_str, "+[-]");
        free(result.value.program_str);
        ck_assert_int_eq(read_back("]", 1).type, ERROR);
        ck_assert_int_eq(read_back("[", 1).type, ERROR);
}
END_TEST

START_TEST(test_range_to_label_expands_counts) {
        struct program p = string_to_program("+++>><");
        char label[32];
        program_range_to_label(&p, 0, p.length, label, sizeof(label));
        ck_assert_str_eq(label, "+++>><");
        free(p.cmds);
}
END_TEST

START_TEST(test_range_to_label_honours_bounds) {
        struct program p = string_to_program("+++>><");
        char label[32];
        program_range_to_label(&p, 1, 2, label, sizeof(label));
        ck_assert_str_eq(label, ">>");
        program_range_to_label(&p, 1, 1, label, sizeof(label));
        ck_assert_str_eq(label, "");
        free(p.cmds);
}
END_TEST

START_TEST(test_range_to_label_renders_synthetic_cmds) {
        // program_to_string() skips these; the label renderer must not.
        struct program p = string_to_program("+[-]");
        optimise_program(&p);
        char label[32];
        program_range_to_label(&p, 0, p.length, label, sizeof(label));
        ck_assert_str_eq(label, "+[-]");
        free(p.cmds);

        p = string_to_program("+[>+<-]");
        optimise_program(&p);
        program_range_to_label(&p, 0, p.length, label, sizeof(label));
        ck_assert_str_eq(label, "+[mul]");
        free(p.cmds);
}
END_TEST

START_TEST(test_range_to_label_truncates) {
        struct program p = string_to_program("++++++++++++++++++++");
        char label[8];
        program_range_to_label(&p, 0, p.length, label, sizeof(label));
        ck_assert_str_eq(label, "++++...");
        ck_assert_uint_eq(strlen(label), sizeof(label) - 1);
        free(p.cmds);
}
END_TEST

START_TEST(test_range_to_label_exact_fit_not_truncated) {
        struct program p = string_to_program("+++");
        char label[4];
        program_range_to_label(&p, 0, p.length, label, sizeof(label));
        ck_assert_str_eq(label, "+++");
        free(p.cmds);
}
END_TEST

TCase *ir_cases(void) {
        TCase *tc_core;
        tc_core = tcase_create("IR");
        tcase_add_test(tc_core, test_to_and_from_string_no_loops);
        tcase_add_test(tc_core, test_to_and_from_string_with_loops);
        tcase_add_test(tc_core, test_to_and_from_string_with_nested_loops);
        tcase_add_test(tc_core, test_deeply_nested_loops);
        tcase_add_loop_test(tc_core, test_read_stream_any_length, 0, 7);
        tcase_add_test(tc_core, test_read_stream_checks_brackets);
        tcase_add_test(tc_core, test_range_to_label_expands_counts);
        tcase_add_test(tc_core, test_range_to_label_honours_bounds);
        tcase_add_test(tc_core, test_range_to_label_renders_synthetic_cmds);
        tcase_add_test(tc_core, test_range_to_label_truncates);
        tcase_add_test(tc_core, test_range_to_label_exact_fit_not_truncated);
        return tc_core;
}

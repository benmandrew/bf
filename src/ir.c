#include "ir.h"

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

size_t program_str_length(struct program *program) {
        size_t length = 0;
        for (size_t cmd_index = 0; cmd_index < program->length; cmd_index++) {
                switch (program->cmds[cmd_index].type) {
                case CMD_SIMPLE_INC:
                case CMD_SIMPLE_DEC:
                case CMD_SIMPLE_RIGHT:
                case CMD_SIMPLE_LEFT:
                case CMD_SIMPLE_OUTPUT:
                case CMD_SIMPLE_INPUT:
                        length += program->cmds[cmd_index].value.simple_count;
                        break;
                case CMD_JUMP_FORWARD:
                case CMD_JUMP_BACK:
                        length++;
                        break;
                case CMD_CLEAR:
                case CMD_MULTIPLY:
                        break;
                default:
                        fprintf(stderr, "Unrecognised cmd_type '%c'\n",
                                program->cmds[cmd_index].type);
                        exit(1);
                }
        }
        return length;
}

size_t n_simple_consecutive(char *source_str, size_t start, size_t source_len,
                            struct cmd *command) {
        size_t consecutive_count = 0;
        char first_char = source_str[start];
        switch (first_char) {
        case '+':
                *command = (struct cmd){.type = CMD_SIMPLE_INC,
                                        .value.simple_count = 1};
                break;
        case '-':
                *command = (struct cmd){.type = CMD_SIMPLE_DEC,
                                        .value.simple_count = 1};
                break;
        case '>':
                *command = (struct cmd){.type = CMD_SIMPLE_RIGHT,
                                        .value.simple_count = 1};
                break;
        case '<':
                *command = (struct cmd){.type = CMD_SIMPLE_LEFT,
                                        .value.simple_count = 1};
                break;
        case '.':
                *command = (struct cmd){.type = CMD_SIMPLE_OUTPUT,
                                        .value.simple_count = 1};
                break;
        case ',':
                *command = (struct cmd){.type = CMD_SIMPLE_INPUT,
                                        .value.simple_count = 1};
                break;
        default:
                fprintf(stderr, "Invalid character '%c'\n",
                        source_str[consecutive_count]);
                exit(1);
        }
        while (start + consecutive_count + 1 < source_len &&
               source_str[start + consecutive_count + 1] == first_char) {
                consecutive_count++;
                command->value.simple_count++;
        }
        return command->value.simple_count - 1;
}

struct program string_to_program(char *source_str) {
        size_t source_len = strlen(source_str);
        struct cmd *cmd_arena = malloc(source_len * sizeof(struct cmd));
        if (!cmd_arena) {
                fprintf(stderr, "Memory allocation failed\n");
                exit(1);
        }
        // The innermost open `[`. Until its `]` is found, each open `[` holds
        // the index of the one around it in jump_index, so nesting can go as
        // deep as the source does.
        size_t open = SIZE_MAX;
        size_t arena_index = 0;
        size_t str_index = 0;
        for (str_index = 0; str_index < source_len; str_index++) {
                switch (source_str[str_index]) {
                case '+':
                case '-':
                case '>':
                case '<':
                case '.':
                case ',':
                        str_index += n_simple_consecutive(
                            source_str, str_index, source_len,
                            &cmd_arena[arena_index]);
                        break;
                case '[':
                        cmd_arena[arena_index] = (struct cmd){
                            .type = CMD_JUMP_FORWARD, .value.jump_index = open};
                        open = arena_index;
                        break;
                case ']': {
                        if (open == SIZE_MAX) {
                                fprintf(stderr, "Unmatched ']'\n");
                                exit(1);
                        }
                        size_t forward = open;
                        open = cmd_arena[forward].value.jump_index;
                        cmd_arena[arena_index] = (struct cmd){
                            .type = CMD_JUMP_BACK, .value.jump_index = forward};
                        cmd_arena[forward].value.jump_index = arena_index;
                        break;
                }
                default:
                        fprintf(stderr, "Invalid character '%c'\n",
                                source_str[str_index]);
                        exit(1);
                }
                arena_index++;
        }
        if (open != SIZE_MAX) {
                fprintf(stderr, "Unmatched '['\n");
                exit(1);
        }
        return (struct program){.cmds = cmd_arena, .length = arena_index};
}

char cmd_type_to_char(enum cmd_type command_type) {
        switch (command_type) {
        case CMD_SIMPLE_INC:
                return '+';
        case CMD_SIMPLE_DEC:
                return '-';
        case CMD_SIMPLE_RIGHT:
                return '>';
        case CMD_SIMPLE_LEFT:
                return '<';
        case CMD_SIMPLE_OUTPUT:
                return '.';
        case CMD_SIMPLE_INPUT:
                return ',';
        case CMD_JUMP_FORWARD:
                return '[';
        case CMD_JUMP_BACK:
                return ']';
        default:
                fprintf(stderr, "Unrecognised cmd_type '%c'\n", command_type);
                exit(1);
        }
}

char *program_to_string(struct program *program) {
        size_t program_str_len = program_str_length(program);
        char *out = malloc(program_str_len * sizeof(char) + 1);
        if (!out) {
                fprintf(stderr, "Memory allocation failed\n");
                exit(1);
        }
        size_t str_index = 0;
        for (size_t cmd_index = 0; cmd_index < program->length; cmd_index++) {
                switch (program->cmds[cmd_index].type) {
                case CMD_SIMPLE_INC:
                case CMD_SIMPLE_DEC:
                case CMD_SIMPLE_RIGHT:
                case CMD_SIMPLE_LEFT:
                case CMD_SIMPLE_OUTPUT:
                case CMD_SIMPLE_INPUT:
                        for (size_t repeat_index = 0;
                             repeat_index <
                             program->cmds[cmd_index].value.simple_count;
                             repeat_index++) {
                                out[str_index++] = cmd_type_to_char(
                                    program->cmds[cmd_index].type);
                        }
                        break;
                case CMD_JUMP_FORWARD:
                case CMD_JUMP_BACK:
                        out[str_index++] =
                            cmd_type_to_char(program->cmds[cmd_index].type);
                        break;
                case CMD_CLEAR:
                case CMD_MULTIPLY:
                        break;
                default:
                        fprintf(stderr, "Unrecognised cmd_type '%c'\n",
                                program->cmds[cmd_index].type);
                        exit(1);
                }
        }
        out[program_str_len] = '\0';
        return out;
}

/// Append `text` to `out`, returning false if it does not fit.
static bool label_append(char *out, size_t out_size, size_t *len,
                         const char *text) {
        for (size_t text_index = 0; text[text_index] != '\0'; text_index++) {
                if (*len + 1 >= out_size) {
                        return false;
                }
                out[(*len)++] = text[text_index];
        }
        return true;
}

void program_range_to_label(struct program *program, size_t start, size_t end,
                            char *out, size_t out_size) {
        assert(out_size >= 4);
        size_t len = 0;
        bool truncated = false;
        for (size_t cmd_index = start; cmd_index < end && !truncated;
             cmd_index++) {
                struct cmd command = program->cmds[cmd_index];
                char symbol[2] = {'\0', '\0'};
                switch (command.type) {
                case CMD_SIMPLE_INC:
                case CMD_SIMPLE_DEC:
                case CMD_SIMPLE_RIGHT:
                case CMD_SIMPLE_LEFT:
                case CMD_SIMPLE_OUTPUT:
                case CMD_SIMPLE_INPUT:
                        symbol[0] = cmd_type_to_char(command.type);
                        for (size_t repeat_index = 0;
                             repeat_index < command.value.simple_count;
                             repeat_index++) {
                                if (!label_append(out, out_size, &len,
                                                  symbol)) {
                                        truncated = true;
                                        break;
                                }
                        }
                        break;
                case CMD_JUMP_FORWARD:
                case CMD_JUMP_BACK:
                        symbol[0] = cmd_type_to_char(command.type);
                        truncated = !label_append(out, out_size, &len, symbol);
                        break;
                case CMD_CLEAR:
                        truncated = !label_append(out, out_size, &len, "[-]");
                        break;
                case CMD_MULTIPLY:
                        truncated = !label_append(out, out_size, &len, "[mul]");
                        break;
                default:
                        fprintf(stderr, "Unrecognised cmd_type '%c'\n",
                                command.type);
                        exit(1);
                }
        }
        if (truncated) {
                // label_append only fails once len has reached out_size - 1, so
                // rewinding by three always lands inside the written region.
                len = out_size - 4;
                memcpy(out + len, "...", 3);
                len += 3;
        }
        out[len] = '\0';
}

char program_contains_output(struct program *program) {
        for (size_t cmd_index = 0; cmd_index < program->length; cmd_index++) {
                if (program->cmds[cmd_index].type == CMD_SIMPLE_OUTPUT) {
                        return 1;
                }
        }
        return 0;
}

// `<>` and `><` are not opposing: the first move can leave the tape, which ends
// the program, so cancelling the pair would hide the error.
static int are_opposing(enum cmd_type a, enum cmd_type b) {
        return (a == CMD_SIMPLE_INC && b == CMD_SIMPLE_DEC) ||
               (a == CMD_SIMPLE_DEC && b == CMD_SIMPLE_INC);
}

static enum cmd_type opposite_type(enum cmd_type t) {
        switch (t) {
        case CMD_SIMPLE_INC:
                return CMD_SIMPLE_DEC;
        case CMD_SIMPLE_DEC:
                return CMD_SIMPLE_INC;
        default:
                return t;
        }
}

static void cancel_opposing(struct program *program) {
        struct cmd *new_cmds = malloc(program->length * sizeof(struct cmd));
        size_t *old_to_new = malloc(program->length * sizeof(size_t));
        size_t *new_to_old = malloc(program->length * sizeof(size_t));
        if (!new_cmds || !old_to_new || !new_to_old) {
                fprintf(stderr, "Memory allocation failed\n");
                exit(1);
        }
        size_t new_len = 0;

        for (size_t old = 0; old < program->length; old++) {
                struct cmd curr = program->cmds[old];
                if (new_len > 0) {
                        struct cmd *prev = &new_cmds[new_len - 1];
                        if (are_opposing(prev->type, curr.type)) {
                                size_t pc = prev->value.simple_count;
                                size_t cc = curr.value.simple_count;
                                if (cc > pc) {
                                        prev->type = opposite_type(prev->type);
                                        prev->value.simple_count = cc - pc;
                                } else if (cc < pc) {
                                        prev->value.simple_count = pc - cc;
                                } else {
                                        old_to_new[new_to_old[new_len - 1]] =
                                            SIZE_MAX;
                                        new_len--;
                                }
                                old_to_new[old] = SIZE_MAX;
                                continue;
                        }
                }
                old_to_new[old] = new_len;
                new_to_old[new_len] = old;
                new_cmds[new_len++] = curr;
        }

        for (size_t i = 0; i < new_len; i++) {
                if (new_cmds[i].type == CMD_JUMP_FORWARD ||
                    new_cmds[i].type == CMD_JUMP_BACK) {
                        size_t old_target =
                            program->cmds[new_to_old[i]].value.jump_index;
                        // Brackets are balanced, so jump_index always names a
                        // command that exists.
                        assert(old_target < program->length);
                        assert(old_to_new[old_target] != SIZE_MAX);
                        new_cmds[i].value.jump_index = old_to_new[old_target];
                }
        }

        free(program->cmds);
        free(old_to_new);
        free(new_to_old);
        program->cmds = new_cmds;
        program->length = new_len;
}

static void detect_clear_loops(struct program *program) {
        struct cmd *new_cmds = malloc(program->length * sizeof(struct cmd));
        size_t *old_to_new = malloc(program->length * sizeof(size_t));
        size_t *new_to_old = malloc(program->length * sizeof(size_t));
        if (!new_cmds || !old_to_new || !new_to_old) {
                fprintf(stderr, "Memory allocation failed\n");
                exit(1);
        }
        size_t new_len = 0;

        for (size_t old = 0; old < program->length;) {
                struct cmd c = program->cmds[old];
                if (c.type == CMD_JUMP_FORWARD && old + 2 < program->length) {
                        struct cmd body = program->cmds[old + 1];
                        struct cmd close = program->cmds[old + 2];
                        // Cells hold 256 values, so an even step never takes an
                        // odd cell to zero, and that loop must not be replaced.
                        if ((body.type == CMD_SIMPLE_INC ||
                             body.type == CMD_SIMPLE_DEC) &&
                            body.value.simple_count % 2 == 1 &&
                            close.type == CMD_JUMP_BACK &&
                            c.value.jump_index == old + 2) {
                                old_to_new[old] = new_len;
                                old_to_new[old + 1] = SIZE_MAX;
                                old_to_new[old + 2] = SIZE_MAX;
                                new_to_old[new_len] = old;
                                new_cmds[new_len++] =
                                    (struct cmd){.type = CMD_CLEAR};
                                old += 3;
                                continue;
                        }
                }
                old_to_new[old] = new_len;
                new_to_old[new_len] = old;
                new_cmds[new_len++] = c;
                old++;
        }

        for (size_t i = 0; i < new_len; i++) {
                if (new_cmds[i].type == CMD_JUMP_FORWARD ||
                    new_cmds[i].type == CMD_JUMP_BACK) {
                        size_t old_target =
                            program->cmds[new_to_old[i]].value.jump_index;
                        // Brackets are balanced, so jump_index always names a
                        // command that exists.
                        assert(old_target < program->length);
                        assert(old_to_new[old_target] != SIZE_MAX);
                        new_cmds[i].value.jump_index = old_to_new[old_target];
                }
        }

        free(program->cmds);
        free(old_to_new);
        free(new_to_old);
        program->cmds = new_cmds;
        program->length = new_len;
}

#define DELTA_RANGE 64

static void detect_multiply_loops(struct program *program) {
        struct cmd *new_cmds = malloc(program->length * sizeof(struct cmd));
        size_t *old_to_new = malloc(program->length * sizeof(size_t));
        size_t *new_to_old = malloc(program->length * sizeof(size_t));
        if (!new_cmds || !old_to_new || !new_to_old) {
                fprintf(stderr, "Memory allocation failed\n");
                exit(1);
        }
        size_t new_len = 0;

        for (size_t old = 0; old < program->length;) {
                struct cmd c = program->cmds[old];
                if (c.type == CMD_JUMP_FORWARD) {
                        size_t close_idx = c.value.jump_index;
                        int valid = 1;
                        int dp_delta = 0;
                        // How far the pointer goes each way. It can go past
                        // every cell that changes, as in `[->+>+-<<]`.
                        int lowest = 0;
                        int highest = 0;
                        int deltas[2 * DELTA_RANGE + 1];
                        memset(deltas, 0, sizeof(deltas));

                        for (size_t k = old + 1; k < close_idx && valid; k++) {
                                struct cmd bk = program->cmds[k];
                                switch (bk.type) {
                                case CMD_SIMPLE_RIGHT:
                                        dp_delta += (int)bk.value.simple_count;
                                        if (dp_delta > DELTA_RANGE ||
                                            dp_delta < -DELTA_RANGE)
                                                valid = 0;
                                        break;
                                case CMD_SIMPLE_LEFT:
                                        dp_delta -= (int)bk.value.simple_count;
                                        if (dp_delta > DELTA_RANGE ||
                                            dp_delta < -DELTA_RANGE)
                                                valid = 0;
                                        break;
                                case CMD_SIMPLE_INC:
                                        deltas[dp_delta + DELTA_RANGE] +=
                                            (int)bk.value.simple_count;
                                        break;
                                case CMD_SIMPLE_DEC:
                                        deltas[dp_delta + DELTA_RANGE] -=
                                            (int)bk.value.simple_count;
                                        break;
                                default:
                                        valid = 0;
                                        break;
                                }
                                if (dp_delta < lowest)
                                        lowest = dp_delta;
                                if (dp_delta > highest)
                                        highest = dp_delta;
                        }

                        if (valid && dp_delta == 0 &&
                            deltas[DELTA_RANGE] == -1) {
                                struct multiply_move moves[MULTIPLY_MOVES_MAX];
                                size_t n_moves = 0;
                                int overflow = 0;
                                for (int d = -DELTA_RANGE;
                                     d <= DELTA_RANGE && !overflow; d++) {
                                        // The furthest cells are kept with a
                                        // factor of zero, for their bounds
                                        // checks.
                                        if (d == 0 ||
                                            (deltas[d + DELTA_RANGE] == 0 &&
                                             d != lowest && d != highest))
                                                continue;
                                        if (n_moves >= MULTIPLY_MOVES_MAX) {
                                                overflow = 1;
                                                break;
                                        }
                                        moves[n_moves++] =
                                            (struct multiply_move){
                                                .offset = d,
                                                .factor =
                                                    deltas[d + DELTA_RANGE]};
                                }
                                if (!overflow) {
                                        for (size_t k = old; k <= close_idx;
                                             k++) {
                                                old_to_new[k] = (k == old)
                                                                    ? new_len
                                                                    : SIZE_MAX;
                                        }
                                        new_to_old[new_len] = old;
                                        struct cmd mc = {
                                            .type = CMD_MULTIPLY,
                                            .value.multiply.n_moves = n_moves};
                                        for (size_t i = 0; i < n_moves; i++)
                                                mc.value.multiply.moves[i] =
                                                    moves[i];
                                        new_cmds[new_len++] = mc;
                                        old = close_idx + 1;
                                        continue;
                                }
                        }
                }
                old_to_new[old] = new_len;
                new_to_old[new_len] = old;
                new_cmds[new_len++] = c;
                old++;
        }

        for (size_t i = 0; i < new_len; i++) {
                if (new_cmds[i].type == CMD_JUMP_FORWARD ||
                    new_cmds[i].type == CMD_JUMP_BACK) {
                        size_t old_target =
                            program->cmds[new_to_old[i]].value.jump_index;
                        // Brackets are balanced, so jump_index always names a
                        // command that exists.
                        assert(old_target < program->length);
                        assert(old_to_new[old_target] != SIZE_MAX);
                        new_cmds[i].value.jump_index = old_to_new[old_target];
                }
        }

        free(program->cmds);
        free(old_to_new);
        free(new_to_old);
        program->cmds = new_cmds;
        program->length = new_len;
}

#undef DELTA_RANGE

void optimise_program(struct program *program) {
        cancel_opposing(program);
        detect_clear_loops(program);
        detect_multiply_loops(program);
}

char program_contains_input(struct program *program) {
        for (size_t cmd_index = 0; cmd_index < program->length; cmd_index++) {
                if (program->cmds[cmd_index].type == CMD_SIMPLE_INPUT) {
                        return 1;
                }
        }
        return 0;
}

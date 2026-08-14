/* Adapted from aic_pico/src/cli.c for TinyUSB CDC interface 0. */
#include "cli.h"

#include <ctype.h>
#include <limits.h>
#include <string.h>
#include <strings.h>

#include "pico/bootrom.h"
#include "pico/unique_id.h"
#include "tusb.h"

#include "debug.h"

#define MAX_COMMANDS 32
#define MAX_PARAMETERS 6

static const char *cli_prompt = "wavepass>";
static const char *cli_logo = "Wavepass Pico CLI";
static const char *commands[MAX_COMMANDS];
static const char *helps[MAX_COMMANDS];
static cmd_handler_t handlers[MAX_COMMANDS];
static int num_commands;
static int max_cmd_len;
static char cmd_buf[256];
static int cmd_len;
static bool was_connected;
static bool welcomed;

static void print_help(void)
{
    pico_unique_board_id_t id;
    uint64_t serial;
    pico_get_unique_board_id(&id);
    memcpy(&serial, &id, sizeof(serial));
    debug_printf("%s\r\n\tSN: %016llx\r\n\tBuilt: %s %s\r\n\r\nAvailable commands:\r\n",
                 cli_logo, (unsigned long long)serial, __DATE__, __TIME__);
    for (int i = 0; i < num_commands; i++) {
        debug_printf("%*s: %s\r\n", max_cmd_len + 2, commands[i], helps[i]);
    }
}

static void handle_help(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    print_help();
}

static void handle_update(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    debug_printf("Boot into update mode.\r\n");
    reset_usb_boot(0, 2);
}

void cli_register(const char *cmd, cmd_handler_t handler, const char *help)
{
    if (num_commands >= MAX_COMMANDS) return;
    commands[num_commands] = cmd;
    handlers[num_commands] = handler;
    helps[num_commands] = help;
    num_commands++;
    int length = (int)strlen(cmd);
    if (length > max_cmd_len) max_cmd_len = length;
}

int cli_match_prefix(const char *str[], int num, const char *prefix)
{
    int match = -1;
    for (int i = 0; i < num && str[i]; i++) {
        size_t length = strlen(prefix);
        if (strncasecmp(str[i], prefix, length) == 0) {
            if (match >= 0) return -2;
            match = i;
        }
    }
    return match;
}

int cli_extract_non_neg_int(const char *param, int len)
{
    if (len == 0) len = (int)strlen(param);
    int result = 0;
    for (int i = 0; i < len; i++) {
        if (!isdigit((unsigned char)param[i])) return -1;
        int digit = param[i] - '0';
        if (result > (INT_MAX - digit) / 10) return -1;
        result = result * 10 + digit;
    }
    return result;
}

static void process_cmd(void)
{
    char *argv[MAX_PARAMETERS];
    char *cmd = strtok(cmd_buf, " \t");
    if (!cmd) return;
    int argc = 0;
    while (argc < MAX_PARAMETERS && (argv[argc] = strtok(NULL, " \t,")) != NULL) argc++;

    int match = cli_match_prefix(commands, num_commands, cmd);
    if (match == -2) {
        debug_printf("Ambiguous command.\r\n");
    } else if (match < 0) {
        debug_printf("Unknown command.\r\n");
        print_help();
    } else {
        handlers[match](argc, argv);
    }
}

void cli_init(const char *prompt, const char *logo)
{
    if (prompt) cli_prompt = prompt;
    if (logo) cli_logo = logo;
    cli_register("?", handle_help, "Display this help message.");
    cli_register("help", handle_help, "Display this help message.");
    cli_register("update", handle_update, "Update firmware.");
}

void cli_task(void)
{
    bool connected = tud_cdc_n_connected(0);
    if (!connected) {
        was_connected = false;
        welcomed = false;
        return;
    }
    if (!was_connected) {
        was_connected = true;
        welcomed = false;
        cmd_len = 0;
    }
    if (!welcomed) {
        welcomed = true;
        print_help();
        debug_printf("\r\n%s", cli_prompt);
    }
    while (tud_cdc_n_available(0)) {
        uint8_t c;
        if (tud_cdc_n_read(0, &c, 1) != 1) return;
        if (c == '\b' || c == 127) {
            if (cmd_len > 0) {
                cmd_len--;
                debug_printf("\b \b");
            }
        } else if (c == '\r' || c == '\n') {
            if (cmd_len == 0) continue;
            cmd_buf[cmd_len] = '\0';
            cmd_len = 0;
            debug_printf("\r\n");
            process_cmd();
            debug_printf("%s", cli_prompt);
        } else if (isprint(c) && cmd_len < (int)sizeof(cmd_buf) - 1) {
            cmd_buf[cmd_len++] = (char)c;
            debug_printf("%c", c);
        }
    }
}

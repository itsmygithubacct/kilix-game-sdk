#include "kilix_game_loop.h"
#include "kilix_game_runtime.h"
#include "kilix_game_audio.h"
#include "kilix_game_policy.h"
#include "kilix_game_collide2d.h"
#include "kilix_game_scores.h"
#include "kilix_game_test.h"
#include "kilix_state_codec.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <linux/joystick.h>

#define CHECK(condition)                                                      \
    do {                                                                      \
        if (!(condition)) {                                                   \
            (void)fprintf(stderr, "%s:%d: check failed: %s\n",             \
                          __FILE__, __LINE__, #condition);                     \
            return false;                                                     \
        }                                                                     \
    } while (false)

static bool test_fixed_step(void)
{
    kilix_game_clock_options options;
    kilix_game_clock clock;
    kilix_game_frame frame;

    kilix_game_clock_options_init(&options);
    options.step_ns = 10;
    options.max_frame_ns = 100;
    options.max_steps_per_frame = 3u;
    CHECK(kilix_game_clock_init(&clock, &options));
    frame = kilix_game_clock_advance(&clock, 1000);
    CHECK(frame.steps == 0u && frame.alpha == 0.0);
    frame = kilix_game_clock_advance(&clock, 1025);
    CHECK(frame.steps == 2u);
    CHECK(frame.alpha > 0.49 && frame.alpha < 0.51);
    frame = kilix_game_clock_advance(&clock, 1040);
    CHECK(frame.steps == 2u && frame.alpha == 0.0);
    frame = kilix_game_clock_advance(&clock, 1240);
    CHECK(frame.steps == 3u);
    CHECK(frame.frame_ns == 100);
    CHECK(frame.dropped_ns == 170);
    CHECK(kilix_game_clock_dropped_ns(&clock) == 170);
    CHECK(kilix_game_clock_total_steps(&clock) == 7u);
    CHECK(kilix_game_clock_step_seconds(&clock) == 1.0e-8);

    /* Backward clocks resynchronize without a negative frame. */
    frame = kilix_game_clock_advance(&clock, 1200);
    CHECK(frame.steps == 0u && frame.frame_ns == 0);
    frame = kilix_game_clock_advance(&clock, 1210);
    CHECK(frame.steps == 1u);

    /* Arbitrary caller-supplied timestamps must saturate rather than overflow
     * before the ordinary frame and catch-up clamps run. */
    options.step_ns = 1;
    options.max_frame_ns = INT64_MAX;
    options.max_steps_per_frame = 1u;
    CHECK(kilix_game_clock_init(&clock, &options));
    kilix_game_clock_reset(&clock, INT64_MIN);
    frame = kilix_game_clock_advance(&clock, INT64_MAX);
    CHECK(frame.frame_ns == INT64_MAX);
    CHECK(frame.steps == 1u && frame.alpha == 0.0);
    CHECK(frame.dropped_ns == INT64_MAX - 1);
    return true;
}

static bool test_clock_validation_and_sleep(void)
{
    kilix_game_clock_options options;
    kilix_game_clock clock;
    int64_t now;

    kilix_game_clock_options_init(&options);
    options.step_ns = 0;
    CHECK(!kilix_game_clock_init(&clock, &options));
    options.step_ns = 20;
    options.max_frame_ns = 10;
    CHECK(!kilix_game_clock_init(&clock, &options));
    options.max_frame_ns = 20;
    options.max_steps_per_frame = 65u;
    CHECK(!kilix_game_clock_init(&clock, &options));
    CHECK(!kilix_game_clock_init(NULL, NULL));
    CHECK(kilix_game_clock_step_seconds(NULL) == 0.0);
    CHECK(kilix_game_clock_total_steps(NULL) == 0u);
    CHECK(kilix_game_clock_dropped_ns(NULL) == 0);
    now = kilix_game_monotonic_ns();
    CHECK(now >= 0);
    CHECK(kilix_game_sleep_until_ns(now));
    CHECK(!kilix_game_sleep_until_ns(-1));
    return true;
}

static bool test_state_codec_embedding(void)
{
    uint8_t payload[8];
    kilixstate_writer writer;
    kilixstate_reader reader;
    uint32_t version;
    int32_t score;

    kilixstate_writer_init(&writer, payload, sizeof payload);
    CHECK(kilixstate_write_u32(&writer, UINT32_C(3)));
    CHECK(kilixstate_write_i32(&writer, INT32_C(-42)));
    CHECK(kilixstate_writer_size(&writer) == sizeof payload);
    kilixstate_reader_init(&reader, payload, sizeof payload);
    CHECK(kilixstate_read_u32(&reader, &version) && version == 3u);
    CHECK(kilixstate_read_i32(&reader, &score) && score == -42);
    CHECK(kilixstate_reader_require_finished(&reader));
    return true;
}

static bool test_pty_and_golden_helpers(void)
{
    static const char message[] = "ordered terminal bytes";
    static const uint8_t first[] = {0u, 10u, 20u, 255u, 4u, 5u, 6u, 7u};
    static const uint8_t second[] = {0u, 12u, 20u, 255u, 4u, 5u, 9u, 7u};
    kilix_test_pty pty;
    kilix_test_image_diff difference;
    char received[64] = "";
    ssize_t count;

    CHECK(kilix_test_pty_open(&pty, 80u, 24u, 640u, 480u));
    CHECK(kilix_test_write_all(pty.slave_fd, message, sizeof message - 1u));
    count = kilix_test_read_available(pty.master_fd, received,
                                      sizeof received, 20);
    CHECK(count == (ssize_t)(sizeof message - 1u));
    CHECK(memcmp(received, message, sizeof message - 1u) == 0);
    CHECK(kilix_test_contains(received, (size_t)count, "terminal", 8u));
    CHECK(!kilix_test_contains(received, (size_t)count, "mouse", 5u));
    CHECK(kilix_test_contains(NULL, 0u, NULL, 0u));
    CHECK(!kilix_test_contains(NULL, 1u, "x", 1u));
    CHECK(!kilix_test_contains("x", 1u, "xy", 2u));
    kilix_test_pty_close(&pty);
    kilix_test_pty_close(&pty);
    errno = 0;
    CHECK(!kilix_test_pty_open(NULL, 80u, 24u, 0u, 0u) && errno == EINVAL);
    CHECK(!kilix_test_write_all(-1, NULL, 0u) && errno == EINVAL);
    CHECK(kilix_test_write_all(STDOUT_FILENO, NULL, 0u));
    CHECK(kilix_test_read_available(-1, NULL, 0u, 0) == -1 &&
          errno == EINVAL);

    CHECK(kilix_test_hash64("hello", 5u) == UINT64_C(0xa430d84680aabd0b));
    difference = kilix_test_diff_rgba(first, second, 2u, 1u);
    CHECK(difference.differing_pixels == 2u);
    CHECK(difference.maximum_channel_delta == 3u);
    difference = kilix_test_diff_rgba(first, second, 2u, 3u);
    CHECK(difference.differing_pixels == 0u);
    difference = kilix_test_diff_rgba(first, second, SIZE_MAX / 4u + 1u, 0u);
    CHECK(difference.differing_pixels == SIZE_MAX / 4u + 1u);
    CHECK(difference.maximum_channel_delta == UINT8_MAX);
    return true;
}

typedef struct host_probe {
    int starts;
    int steps;
    int renders;
    int stops;
    bool fail_start;
    bool fail_step;
    bool fail_render;
    bool raise_term;
} host_probe;

static bool host_start(kilix_game_host *host, void *user)
{
    host_probe *probe = user;
    CHECK(host != NULL);
    ++probe->starts;
    return !probe->fail_start;
}

static bool host_step(kilix_game_host *host, void *user, double step_seconds)
{
    host_probe *probe = user;
    CHECK(host != NULL && step_seconds > 0.0);
    ++probe->steps;
    return !probe->fail_step;
}

static bool host_render(kilix_game_host *host, void *user, double alpha)
{
    host_probe *probe = user;
    CHECK(alpha >= 0.0 && alpha < 1.0);
    ++probe->renders;
    if (probe->raise_term && probe->renders == 1) CHECK(raise(SIGTERM) == 0);
    if (probe->fail_render) return false;
    if (probe->renders == 2) kilix_game_host_request_stop(host);
    return true;
}

static void host_stop(kilix_game_host *host, void *user)
{
    host_probe *probe = user;
    (void)host;
    ++probe->stops;
}

static bool test_runtime_host_and_signals(void)
{
    kilix_game_signal_scope signals;
    kilix_game_signal_scope second_scope;
    kilix_game_host host;
    kilix_game_host_options options;
    kilix_game_host_callbacks callbacks = {0};
    host_probe probe = {0};
    kittyin_event event = {0};
    errno = 0;
    CHECK(!kilix_game_signals_install(NULL) && errno == EINVAL);
    CHECK(kilix_game_signals_install(&signals));
    errno = 0;
    CHECK(!kilix_game_signals_install(&second_scope) && errno == EBUSY);
    CHECK(raise(SIGTERM) == 0);
    CHECK(kilix_game_signals_requested(&signals));
    CHECK(kilix_game_signals_number(&signals) == SIGTERM);
    kilix_game_signals_restore(&signals);
    CHECK(kilix_game_signals_install(&signals));
    CHECK(raise(SIGTSTP) == 0);
    CHECK(kilix_game_signals_suspend_requested(&signals));
    CHECK(!kilix_game_signals_requested(&signals));
    kilix_game_signals_restore(&signals);

    event.kind = KITTYIN_EVENT_KEY;
    event.data.key.key = (uint32_t)'Q';
    CHECK(kilix_game_event_letter(&event, 'q'));
    CHECK(!kilix_game_event_letter(&event, 'x'));

    kilix_game_host_options_init(&options);
    options.headless = true;
    options.install_signals = false;
    options.idle_sleep_ns = 0;
    options.max_frames = 8u;
    callbacks.start = host_start;
    callbacks.render = host_render;
    callbacks.stop = host_stop;
    CHECK(kilix_game_host_run(&host, &options, &callbacks, &probe) ==
          EXIT_SUCCESS);
    CHECK(probe.starts == 1 && probe.renders == 2 && probe.stops == 1);
    CHECK(host.frame_count == 2u && !host.running && !host.terminal_started);
    CHECK(host.suspension_count == 0u);
    return true;
}

static bool test_runtime_failure_paths(void)
{
    kilix_game_host host;
    kilix_game_host original;
    kilix_game_host_options options;
    kilix_game_host_callbacks callbacks = {0};
    host_probe probe = {0};
    kilix_test_pty pty;
    int null_fd;

    callbacks.start = host_start;
    callbacks.step = host_step;
    callbacks.render = host_render;
    callbacks.stop = host_stop;
    kilix_game_host_options_init(&options);
    options.headless = true;
    options.install_signals = false;
    options.idle_sleep_ns = 0;
    options.clock.step_ns = 0;
    (void)memset(&host, 0xa5, sizeof host);
    original = host;
    CHECK(kilix_game_host_run(&host, &options, &callbacks, &probe) ==
          EXIT_FAILURE);
    CHECK(memcmp(&host, &original, sizeof host) == 0);

    kilix_game_host_options_init(&options);
    options.headless = true;
    options.install_signals = false;
    options.idle_sleep_ns = 0;
    options.max_frames = 4u;
    probe = (host_probe){0};
    probe.fail_start = true;
    CHECK(kilix_game_host_run(&host, &options, &callbacks, &probe) ==
          EXIT_FAILURE);
    CHECK(probe.starts == 1 && probe.stops == 1 && probe.renders == 0);

    probe = (host_probe){0};
    probe.fail_render = true;
    CHECK(kilix_game_host_run(&host, &options, &callbacks, &probe) ==
          EXIT_FAILURE);
    CHECK(probe.starts == 1 && probe.renders == 1 && probe.stops == 1);

    options.clock.step_ns = 1;
    options.clock.max_frame_ns = 1000000;
    options.clock.max_steps_per_frame = 2u;
    probe = (host_probe){0};
    CHECK(kilix_game_host_run(&host, &options, &callbacks, &probe) ==
          EXIT_SUCCESS);
    CHECK(probe.starts == 1 && probe.steps > 0 && probe.renders == 2 &&
          probe.stops == 1);

    kilix_game_host_options_init(&options);
    options.headless = true;
    options.idle_sleep_ns = 0;
    options.max_frames = 4u;
    probe = (host_probe){0};
    probe.raise_term = true;
    CHECK(kilix_game_host_run(&host, &options, &callbacks, &probe) ==
          EXIT_SUCCESS);
    CHECK(probe.renders == 1 && probe.stops == 1);

    null_fd = open("/dev/null", O_RDWR);
    CHECK(null_fd >= 0);
    kilix_game_host_options_init(&options);
    options.input_fd = null_fd;
    options.output_fd = null_fd;
    options.install_signals = false;
    options.idle_sleep_ns = 0;
    options.max_frames = 1u;
    probe = (host_probe){0};
    CHECK(kilix_game_host_run(&host, &options, &callbacks, &probe) ==
          EXIT_FAILURE);
    CHECK(host.terminal_errno != 0 && probe.starts == 0 && probe.stops == 0);
    CHECK(close(null_fd) == 0);

    CHECK(kilix_test_pty_open(&pty, 80u, 24u, 640u, 480u));
    kilix_game_host_options_init(&options);
    options.input_fd = pty.slave_fd;
    options.output_fd = pty.slave_fd;
    options.install_signals = false;
    options.idle_sleep_ns = 0;
    options.max_frames = 1u;
    options.terminal.framebuffer.probe_graphics = false;
    options.terminal.framebuffer.install_winch_handler = false;
    options.terminal.framebuffer.transport = KITTYFB_TRANSPORT_INLINE;
    options.terminal.framebuffer.min_width = 16u;
    options.terminal.framebuffer.max_width = 16u;
    options.terminal.framebuffer.min_height = 8u;
    options.terminal.framebuffer.max_height = 8u;
    options.terminal.keyboard.probe_timeout_ms = 0;
    probe = (host_probe){0};
    CHECK(kilix_game_host_run(&host, &options, &callbacks, &probe) ==
          EXIT_SUCCESS);
    CHECK(host.frame_count == 1u && !host.terminal_started);
    CHECK(probe.starts == 1 && probe.renders == 1 && probe.stops == 1);
    kilix_test_pty_close(&pty);
    return true;
}

static bool same_signal_handler(const struct sigaction *first,
                                const struct sigaction *second)
{
    if ((first->sa_flags & SA_SIGINFO) != (second->sa_flags & SA_SIGINFO))
        return false;
    if ((first->sa_flags & SA_SIGINFO) != 0)
        return first->sa_sigaction == second->sa_sigaction;
    return first->sa_handler == second->sa_handler;
}

static bool test_crash_signals(void)
{
    kilix_game_signal_scope signals;
    struct sigaction previous;
    struct sigaction current;
    pid_t child;
    int child_status = 0;

    /* Installing the scope must claim the crash-class signals and restoring
     * it must hand back the previous dispositions. */
    CHECK(sigaction(SIGSEGV, NULL, &previous) == 0);
    CHECK(kilix_game_signals_install(&signals));
    CHECK(sigaction(SIGSEGV, NULL, &current) == 0 &&
          !same_signal_handler(&current, &previous));
    CHECK(sigaction(SIGFPE, NULL, &current) == 0 &&
          current.sa_handler != SIG_DFL);
    kilix_game_signals_restore(&signals);
    CHECK(sigaction(SIGSEGV, NULL, &current) == 0 &&
          same_signal_handler(&current, &previous));

    /* The handler must re-raise with the default disposition, so a crashing
     * process still dies with the original signal. No terminal is registered
     * here; the restore step is a no-op in this child. */
    child = fork();
    CHECK(child >= 0);
    if (child == 0) {
        if (!kilix_game_signals_install(&signals)) _exit(90);
        (void)raise(SIGSEGV);
        _exit(91);   /* unreachable when the handler re-raises correctly */
    }
    CHECK(waitpid(child, &child_status, 0) == child);
    CHECK(WIFSIGNALED(child_status) && WTERMSIG(child_status) == SIGSEGV);
    return true;
}

static bool test_data_root_from_executable(void)
{
    char root[512];
    char expected[512];
    char executable[256];
    ssize_t length;
    char *slash;

    /* The environment override wins unconditionally. */
    CHECK(setenv("KILIX_KIT_TEST_DATA", "/nonexistent/override", 1) == 0);
    CHECK(kilix_game_data_root_from_executable(
        "KILIX_KIT_TEST_DATA", "assets", NULL, root, sizeof root));
    CHECK(strcmp(root, "/nonexistent/override") == 0);
    CHECK(unsetenv("KILIX_KIT_TEST_DATA") == 0);

    /* A directory beside the executable is found from any cwd. */
    length = readlink("/proc/self/exe", executable, sizeof executable - 1u);
    CHECK(length > 0);
    executable[length] = '\0';
    slash = strrchr(executable, '/');
    CHECK(slash != NULL);
    *slash = '\0';
    CHECK(snprintf(expected, sizeof expected, "%s/kit-root-probe",
                   executable) < (int)sizeof expected);
    (void)rmdir(expected);
    CHECK(mkdir(expected, 0755) == 0);
    CHECK(kilix_game_data_root_from_executable(
        NULL, "kit-root-probe", NULL, root, sizeof root));
    CHECK(strcmp(root, expected) == 0);
    CHECK(rmdir(expected) == 0);

    /* With nothing found, the local subdirectory is the cwd-relative
     * fallback. */
    CHECK(kilix_game_data_root_from_executable(
        NULL, "no-such-dir-anywhere", "also-missing", root, sizeof root));
    CHECK(strcmp(root, "no-such-dir-anywhere") == 0);
    CHECK(!kilix_game_data_root_from_executable(NULL, NULL, NULL, root,
                                                sizeof root));
    CHECK(!kilix_game_data_root_from_executable(NULL, "assets", NULL, root,
                                                1u));
    return true;
}

static bool test_audio_validation(void)
{
    kilix_game_audio audio = {0};
    kilix_game_audio_options options;
    kilix_game_audio_cue_spec cues[2] = {
        {0u, 0u, "missing.wav", 1.0f, 1.0f, false},
        {0u, 0u, "also-missing.wav", 1.0f, 1.0f, false}
    };
    kilix_game_music_scene_spec scenes[2] = {
        {7u, 0u, 0u, 1.0f, true},
        {7u, 0u, 0u, 1.0f, false}
    };
    char error[160];

    CHECK(kilix_game_data_path_is_safe("audio/.hidden.wav"));
    CHECK(!kilix_game_data_path_is_safe(NULL));
    CHECK(!kilix_game_data_path_is_safe(""));
    CHECK(!kilix_game_data_path_is_safe("/absolute"));
    CHECK(!kilix_game_data_path_is_safe("."));
    CHECK(!kilix_game_data_path_is_safe("a//b"));
    CHECK(!kilix_game_data_path_is_safe("a/./b"));
    CHECK(!kilix_game_data_path_is_safe("a/../b"));
    CHECK(!kilix_game_data_path_is_safe("a\\b"));

    kilix_game_audio_options_init(&options);
    options.cue_count = 1u;
    options.cues = cues;
    options.cue_spec_count = 1u;
    options.start_mixer = false;
    CHECK(kilix_game_audio_init(&audio, &options, error, sizeof error));
    CHECK(kilix_game_audio_is_ready(&audio));
    CHECK(!kilix_game_audio_is_running(&audio));
    CHECK(audio.loaded_cues == 0u && audio.loaded_variants == 0u);
    CHECK(kilix_game_audio_play(&audio, 0u, KILIX_GAME_AUDIO_BUS_SFX,
                                1.0f, 1.0f) == -1);
    CHECK(!kilix_game_audio_set_scene(&audio, 7u));
    kilix_game_audio_set_bus(&audio, KILIX_GAME_AUDIO_BUS_MASTER, 9.0f);
    CHECK(kilix_game_audio_bus_gain(&audio, KILIX_GAME_AUDIO_BUS_MASTER) ==
          2.0f);
    kilix_game_audio_fade_bus(&audio, KILIX_GAME_AUDIO_BUS_MASTER, 1.0f,
                              0.0f);
    CHECK(kilix_game_audio_bus_gain(&audio, KILIX_GAME_AUDIO_BUS_MASTER) ==
          1.0f);
    kilix_game_audio_shutdown(&audio);

    options.cue_count = 0u;
    CHECK(!kilix_game_audio_init(&audio, &options, error, sizeof error));
    options.cue_count = 1u;
    options.cue_spec_count = PCMMIX_BANK_VARIANTS_MAX + 1u;
    CHECK(!kilix_game_audio_init(&audio, &options, error, sizeof error));
    options.cue_spec_count = 2u;
    CHECK(!kilix_game_audio_init(&audio, &options, error, sizeof error));
    options.cue_spec_count = 0u;
    options.cues = NULL;
    options.scenes = scenes;
    options.scene_count = 2u;
    CHECK(!kilix_game_audio_init(&audio, &options, error, sizeof error));
    return true;
}

static void little16(uint8_t *bytes, uint16_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
}

static void little32(uint8_t *bytes, uint32_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
    bytes[2] = (uint8_t)(value >> 16);
    bytes[3] = (uint8_t)(value >> 24);
}

static bool write_test_wav(const char *path)
{
    static const int16_t samples[4] = {12000, -6000, 3000, 0};
    uint8_t wav[52] = {0};
    FILE *stream;
    memcpy(wav, "RIFF", 4u);
    little32(wav + 4u, 44u);
    memcpy(wav + 8u, "WAVEfmt ", 8u);
    little32(wav + 16u, 16u);
    little16(wav + 20u, 1u);
    little16(wav + 22u, 1u);
    little32(wav + 24u, 44100u);
    little32(wav + 28u, 88200u);
    little16(wav + 32u, 2u);
    little16(wav + 34u, 16u);
    memcpy(wav + 36u, "data", 4u);
    little32(wav + 40u, 8u);
    little16(wav + 44u, (uint16_t)samples[0]);
    little16(wav + 46u, (uint16_t)samples[1]);
    little16(wav + 48u, (uint16_t)samples[2]);
    little16(wav + 50u, (uint16_t)samples[3]);
    stream = fopen(path, "wb");
    if (!stream) return false;
    return fwrite(wav, 1u, sizeof wav, stream) == sizeof wav &&
           fclose(stream) == 0;
}

static int cli_probe(void *user, int argument_count,
                     const char *const *arguments)
{
    int *calls = user;
    if (argument_count != 1 || strcmp(arguments[0], "fixture") != 0) return 7;
    ++*calls;
    return 3;
}

static bool test_audio_cli_and_golden(void)
{
    char directory[] = "/tmp/kilix-game-kit-test-XXXXXX";
    char wav_path[1024];
    char ppm_path[1024];
    char error[200];
    kilix_game_audio audio = {0};
    kilix_game_audio_options options;
    kilix_game_audio_cue_spec cue = {0u, 0u, "cue.wav", 1.0f, 1.0f, true};
    kilix_game_music_scene_spec scene = {7u, 0u, 0u, 0.8f, true};
    int16_t mixed[8] = {0};
    char *arguments[] = {(char *)"game", (char *)"--fixture",
                         (char *)"fixture", NULL};
    kilix_test_cli_command command = {"--fixture", 1, 1, cli_probe};
    int cli_calls = 0;
    int exit_code = 0;
    static const uint8_t rgba[16] = {
        255u, 0u, 0u, 255u, 0u, 255u, 0u, 255u,
        0u, 0u, 255u, 255u, 255u, 255u, 255u, 255u
    };
    kilix_test_golden_suite suite;
    uint64_t suite_hash;
    static const uint8_t expected_ppm[] = {
        'P', '6', '\n', '2', ' ', '2', '\n', '2', '5', '5', '\n',
        255u, 0u, 0u, 0u, 255u, 0u,
        0u, 0u, 255u, 255u, 255u, 255u
    };
    uint8_t ppm[sizeof expected_ppm];
    FILE *stream;
    CHECK(mkdtemp(directory) != NULL);
    CHECK(snprintf(wav_path, sizeof wav_path, "%s/cue.wav", directory) > 0);
    CHECK(snprintf(ppm_path, sizeof ppm_path, "%s/frame.ppm", directory) > 0);
    CHECK(write_test_wav(wav_path));
    CHECK(kilix_game_data_path_is_safe("audio/cue.wav"));
    CHECK(!kilix_game_data_path_is_safe("../cue.wav"));

    kilix_game_audio_options_init(&options);
    options.cue_count = 2u;
    options.data.local_root = directory;
    options.cues = &cue;
    options.cue_spec_count = 1u;
    options.scenes = &scene;
    options.scene_count = 1u;
    options.mixer.offline = true;
    options.require_mixer = true;
    CHECK(kilix_game_audio_init(&audio, &options, error, sizeof error));
    CHECK(kilix_game_audio_is_ready(&audio) &&
          kilix_game_audio_is_running(&audio));
    CHECK(audio.loaded_cues == 1u && audio.loaded_variants == 1u);
    CHECK(kilix_game_audio_play(&audio, 0u, KILIX_GAME_AUDIO_BUS_SFX,
                                1.0f, 1.0f) > 0);
    pcmmix_mix_block(&audio.mixer, mixed, 8u);
    CHECK(mixed[0] != 0 || mixed[1] != 0);
    CHECK(kilix_game_audio_set_scene(&audio, 7u));
    CHECK(pcmmix_music_current(&audio.mixer) != NULL);
    kilix_game_audio_fade_bus(&audio, KILIX_GAME_AUDIO_BUS_MUSIC, 0.0f, 1.0f);
    kilix_game_audio_update(&audio, 0.25f);
    CHECK(kilix_game_audio_bus_gain(&audio, KILIX_GAME_AUDIO_BUS_MUSIC) > 0.74f &&
          kilix_game_audio_bus_gain(&audio, KILIX_GAME_AUDIO_BUS_MUSIC) < 0.76f);
    kilix_game_audio_stop_music(&audio, 0.1f);
    kilix_game_audio_shutdown(&audio);

    CHECK(kilix_test_cli_dispatch(3, arguments, &command, 1u, &cli_calls,
                                  &exit_code));
    CHECK(cli_calls == 1 && exit_code == 3);
    kilix_test_golden_suite_init(&suite);
    CHECK(kilix_test_golden_add(&suite, "hello", 5u,
                                UINT64_C(0xa430d84680aabd0b)));
    suite_hash = suite.suite_hash;
    CHECK(kilix_test_golden_finish(&suite, suite_hash));
    CHECK(kilix_test_write_ppm_rgba(ppm_path, rgba, 2u, 2u, 8u));
    stream = fopen(ppm_path, "rb");
    CHECK(stream != NULL);
    CHECK(fread(ppm, 1u, sizeof ppm, stream) == sizeof ppm);
    CHECK(fgetc(stream) == EOF);
    CHECK(fclose(stream) == 0);
    CHECK(memcmp(ppm, expected_ppm, sizeof ppm) == 0);
    CHECK(!kilix_test_write_ppm_rgba(ppm_path, rgba, 2u, 2u, 7u));
    CHECK(unlink(ppm_path) == 0);
    CHECK(unlink(wav_path) == 0);
    CHECK(rmdir(directory) == 0);
    return true;
}

/* The 2-3-2 reference policy shared with tests/test_kilix_policy.py: both
 * sides must produce this exact blob digest. */
static const float policy_parameters[17] = {
    1.0f, -1.0f, 0.5f, 0.5f, -2.0f, 1.0f,   /* W1 [3][2] */
    0.0f, 0.25f, -0.5f,                     /* b1 */
    1.0f, 2.0f, -1.0f, -1.0f, 0.5f, 3.0f,   /* W2 [2][3] */
    0.1f, -0.2f                             /* b2 */
};
#define POLICY_BLOB_SIZE 108u

static void put_u32(uint8_t *bytes, uint32_t value)
{
    for (unsigned index = 0; index < 4u; index++)
        bytes[index] = (uint8_t)(value >> (8u * index));
}

static void put_f32(uint8_t *bytes, float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    put_u32(bytes, bits);
}

static void seal_policy(uint8_t *blob, size_t size)
{
    uint64_t digest = kilix_policy_fnv1a64(blob, size - 8u);
    put_u32(blob + size - 8u, (uint32_t)digest);
    put_u32(blob + size - 4u, (uint32_t)(digest >> 32));
}

static void build_policy(uint8_t blob[POLICY_BLOB_SIZE])
{
    static const uint32_t widths[3] = {2u, 3u, 2u};
    memcpy(blob, "KXPOLICY", 8u);
    put_u32(blob + 8, 1u);
    put_u32(blob + 12, 2u);
    for (unsigned index = 0; index < 3u; index++)
        put_u32(blob + 16u + 4u * index, widths[index]);
    put_f32(blob + 28, 1.5f);
    for (unsigned index = 0; index < 17u; index++)
        put_f32(blob + 32u + 4u * index, policy_parameters[index]);
    seal_policy(blob, POLICY_BLOB_SIZE);
}

static bool policy_rejects(const uint8_t *blob, size_t size,
                           kilix_policy_status expected)
{
    kilix_policy policy;
    kilix_policy_status status = kilix_policy_load(&policy, blob, size);
    bool zeroed = policy.parameters == NULL && policy.layer_count == 0u;
    kilix_policy_free(&policy);
    return status == expected && zeroed;
}

static bool test_policy_forward_and_helpers(void)
{
    uint8_t blob[POLICY_BLOB_SIZE];
    kilix_policy policy;
    float inputs[2] = {2.0f, 1.0f};
    float logits[2];
    float probabilities[2];

    build_policy(blob);
    CHECK(kilix_policy_fnv1a64(blob, POLICY_BLOB_SIZE - 8u) ==
          UINT64_C(0xc08fcc42e5238118));
    CHECK(kilix_policy_load(&policy, blob, sizeof blob) == KILIX_POLICY_OK);
    CHECK(policy.layer_count == 2u && policy.parameter_count == 17u);
    CHECK(kilix_policy_input_count(&policy) == 2u);
    CHECK(kilix_policy_output_count(&policy) == 2u);
    CHECK(policy.temperature == 1.5f);
    CHECK(policy.digest == UINT64_C(0xc08fcc42e5238118));

    /* h = relu([1, 1.75, -3.5]) = [1, 1.75, 0] */
    CHECK(kilix_policy_forward(&policy, inputs, 2u, logits, 2u) ==
          KILIX_POLICY_OK);
    CHECK(fabsf(logits[0] - 4.6f) < 1e-6f);
    CHECK(fabsf(logits[1] - -0.325f) < 1e-6f);
    CHECK(kilix_policy_argmax(logits, 2u) == 0u);
    CHECK(kilix_policy_forward(&policy, inputs, 3u, logits, 2u) ==
          KILIX_POLICY_ERR_ARGUMENT);
    CHECK(kilix_policy_forward(&policy, inputs, 2u, logits, 1u) ==
          KILIX_POLICY_ERR_ARGUMENT);
    CHECK(kilix_policy_forward(NULL, inputs, 2u, logits, 2u) ==
          KILIX_POLICY_ERR_ARGUMENT);

    CHECK(kilix_policy_softmax(logits, 2u, policy.temperature, probabilities));
    CHECK(fabsf(probabilities[0] + probabilities[1] - 1.0f) < 1e-6f);
    CHECK(fabsf(probabilities[0] -
                1.0f / (1.0f + expf((-0.325f - 4.6f) / 1.5f))) < 1e-5f);
    CHECK(!kilix_policy_softmax(NULL, 2u, 1.0f, probabilities));
    CHECK(kilix_policy_softmax(logits, 2u, -1.0f, probabilities));

    const float ties[3] = {1.0f, 3.0f, 3.0f};
    CHECK(kilix_policy_argmax(ties, 3u) == 1u);
    CHECK(kilix_policy_argmax(NULL, 3u) == 0u);

    kilix_policy_free(&policy);
    CHECK(policy.parameters == NULL && kilix_policy_input_count(&policy) == 0u);
    kilix_policy_free(NULL);
    CHECK(kilix_policy_status_string(KILIX_POLICY_ERR_DIGEST) != NULL);
    return true;
}

/* The width contract is literal, not the macro, so lowering the bound
   fails here: 1 -> 1024 -> 1024 with known outputs writes and reads every
   element of the scratch rows (hidden[r] = 1 + r, then identity), and
   1025 is refused. */
static bool test_policy_full_width(void)
{
    enum { WIDE = 1024 };
    CHECK(KILIX_POLICY_MAX_WIDTH == WIDE);
    size_t parameters = (size_t)WIDE * 2u + (size_t)WIDE * WIDE + WIDE;
    size_t size = 16u + 4u * 3u + 4u + 4u * parameters + 8u;
    uint8_t *blob = calloc(1u, size);
    float *inputs = NULL, *outputs = NULL;
    kilix_policy policy;
    bool ok = false;

    CHECK(blob != NULL);
    memcpy(blob, "KXPOLICY", 8u);
    put_u32(blob + 8, 1u);
    put_u32(blob + 12, 2u);
    put_u32(blob + 16, 1u);
    put_u32(blob + 20, WIDE);
    put_u32(blob + 24, WIDE);
    put_f32(blob + 28, 1.0f);
    uint8_t *cursor = blob + 32;
    for (unsigned row = 0; row < WIDE; row++) put_f32(cursor + 4u * row, 1.0f);
    cursor += 4u * WIDE;
    for (unsigned row = 0; row < WIDE; row++) put_f32(cursor + 4u * row, (float)row);
    cursor += 4u * WIDE;
    for (unsigned row = 0; row < WIDE; row++)
        put_f32(cursor + 4u * ((size_t)row * WIDE + row), 1.0f);  /* zeros elsewhere */
    seal_policy(blob, size);

    float one = 1.0f;
    inputs = &one;
    outputs = calloc(WIDE, sizeof *outputs);
    CHECK(outputs != NULL);
    CHECK(kilix_policy_load(&policy, blob, size) == KILIX_POLICY_OK);
    CHECK(kilix_policy_forward(&policy, inputs, 1u, outputs, WIDE) == KILIX_POLICY_OK);
    CHECK(outputs[0] == 1.0f && outputs[WIDE - 1] == (float)WIDE);
    CHECK(kilix_policy_argmax(outputs, WIDE) == WIDE - 1u);
    kilix_policy_free(&policy);

    put_u32(blob + 24, WIDE + 1u);         /* one past the bound: refused */
    seal_policy(blob, size);
    CHECK(policy_rejects(blob, size, KILIX_POLICY_ERR_SHAPE));
    ok = true;
    free(outputs);
    free(blob);
    return ok;
}

static bool test_policy_rejects_damage(void)
{
    uint8_t blob[POLICY_BLOB_SIZE];
    uint8_t larger[POLICY_BLOB_SIZE + 1u];
    kilix_policy policy;

    build_policy(blob);
    CHECK(kilix_policy_load(NULL, blob, sizeof blob) ==
          KILIX_POLICY_ERR_ARGUMENT);
    CHECK(policy_rejects(NULL, sizeof blob, KILIX_POLICY_ERR_ARGUMENT));
    for (size_t size = 0; size < sizeof blob; size++)
        CHECK(policy_rejects(blob, size, KILIX_POLICY_ERR_TRUNCATED));
    memcpy(larger, blob, sizeof blob);
    larger[sizeof blob] = 0u;
    CHECK(policy_rejects(larger, sizeof larger, KILIX_POLICY_ERR_SIZE));

    build_policy(blob);
    blob[0] = 'k';
    CHECK(policy_rejects(blob, sizeof blob, KILIX_POLICY_ERR_MAGIC));
    build_policy(blob);
    put_u32(blob + 8, 2u);
    CHECK(policy_rejects(blob, sizeof blob, KILIX_POLICY_ERR_VERSION));
    build_policy(blob);
    put_u32(blob + 12, 0u);
    CHECK(policy_rejects(blob, sizeof blob, KILIX_POLICY_ERR_SHAPE));
    build_policy(blob);
    put_u32(blob + 12, KILIX_POLICY_MAX_LAYERS + 1u);
    CHECK(policy_rejects(blob, sizeof blob, KILIX_POLICY_ERR_SHAPE));
    build_policy(blob);
    put_u32(blob + 20, KILIX_POLICY_MAX_WIDTH + 1u);
    CHECK(policy_rejects(blob, sizeof blob, KILIX_POLICY_ERR_SHAPE));

    /* Every single-bit flip in the body is caught by the digest or an
       earlier structural check -- never loaded. */
    for (size_t byte = 0; byte < sizeof blob; byte++) {
        for (unsigned bit = 0; bit < 8u; bit++) {
            build_policy(blob);
            blob[byte] ^= (uint8_t)(1u << bit);
            CHECK(kilix_policy_load(&policy, blob, sizeof blob) !=
                  KILIX_POLICY_OK);
        }
    }

    /* Resealed damage: a non-finite parameter or temperature with a valid
       digest is still refused. */
    build_policy(blob);
    put_f32(blob + 32, NAN);
    seal_policy(blob, sizeof blob);
    CHECK(policy_rejects(blob, sizeof blob, KILIX_POLICY_ERR_NONFINITE));
    build_policy(blob);
    put_f32(blob + 28, 0.0f);
    seal_policy(blob, sizeof blob);
    CHECK(policy_rejects(blob, sizeof blob, KILIX_POLICY_ERR_NONFINITE));
    build_policy(blob);
    put_f32(blob + 28, INFINITY);
    seal_policy(blob, sizeof blob);
    CHECK(policy_rejects(blob, sizeof blob, KILIX_POLICY_ERR_NONFINITE));
    return true;
}

static bool near(double a, double b, double tolerance)
{
    return fabs(a - b) <= tolerance;
}

static bool test_collide2d_sweeps(void)
{
    kilix_hit2d hit;
    kilix_capsule2d wall = {{0.0, 0.0}, {100.0, 0.0}, 0.0};
    kilix_capsule2d thick = {{0.0, 0.0}, {100.0, 0.0}, 5.0};
    kilix_arc2d arc = {{0.0, 0.0}, 100.0, 0.0, 3.14159265358979323846, 2.0};
    unsigned i;

    /* Straight down onto a thin wall: contact one radius above it. */
    CHECK(kilix_sweep_circle_capsule(kilix_v2(50.0, 20.0), kilix_v2(0.0, -40.0),
                                     10.0, &wall, &hit));
    CHECK(near(hit.t, 0.25, 1e-12) && !hit.overlapping);
    CHECK(near(hit.normal.x, 0.0, 1e-12) && near(hit.normal.y, 1.0, 1e-12));
    /* From below the wall is two-sided. */
    CHECK(kilix_sweep_circle_capsule(kilix_v2(50.0, -20.0), kilix_v2(0.0, 40.0),
                                     10.0, &wall, &hit));
    CHECK(near(hit.t, 0.25, 1e-12) && near(hit.normal.y, -1.0, 1e-12));
    /* Moving away or parallel never hits. */
    CHECK(!kilix_sweep_circle_capsule(kilix_v2(50.0, 20.0), kilix_v2(0.0, 40.0),
                                      10.0, &wall, &hit) && !hit.hit);
    CHECK(!kilix_sweep_circle_capsule(kilix_v2(-50.0, 20.0), kilix_v2(300.0, 0.0),
                                      10.0, &wall, &hit));
    /* The rounded end cap. */
    CHECK(kilix_sweep_circle_capsule(kilix_v2(130.0, 0.0), kilix_v2(-40.0, 0.0),
                                     10.0, &thick, &hit));
    CHECK(near(hit.t, 0.375, 1e-12) && near(hit.normal.x, 1.0, 1e-12));
    /* No tunnelling: absurd speeds through a zero-thickness wall at many
     * angles all report a hit before the far side. */
    for (i = 0; i < 64u; ++i) {
        double angle = -3.0 + 6.0 * (double)i / 64.0 * 0.5;
        kilix_vec2 start = kilix_v2(50.0 + 1000.0 * sin(angle), 1000.0 * cos(angle) + 11.0);
        kilix_vec2 travel = kilix_v2(-2.0e6 * sin(angle), -2.0e6 * cos(angle));
        CHECK(kilix_sweep_circle_capsule(start, travel, 10.0, &wall, &hit));
        CHECK(hit.t > 0.0 && hit.t < 1.0);
        CHECK(hit.point.y >= 10.0 - 1e-6 || kilix_v2_length(kilix_v2_sub(hit.point, wall.a)) >= 10.0 - 1e-6 ||
              kilix_v2_length(kilix_v2_sub(hit.point, wall.b)) >= 10.0 - 1e-6);
    }
    /* Overlap reported only while approaching. */
    CHECK(kilix_sweep_circle_capsule(kilix_v2(50.0, 5.0), kilix_v2(0.0, -1.0),
                                     10.0, &wall, &hit));
    CHECK(hit.overlapping && hit.t == 0.0 && near(hit.normal.y, 1.0, 1e-12));
    CHECK(!kilix_sweep_circle_capsule(kilix_v2(50.0, 5.0), kilix_v2(0.0, 1.0),
                                      10.0, &wall, NULL));
    /* Circles. */
    CHECK(kilix_sweep_circle_circle(kilix_v2(-50.0, 0.0), kilix_v2(100.0, 0.0),
                                    5.0, kilix_v2(0.0, 0.0), 15.0, &hit));
    CHECK(near(hit.t, 0.3, 1e-12) && near(hit.normal.x, -1.0, 1e-12));
    /* Arcs: outer face from outside, inner face from inside, caps, and a
     * miss through the open half of the circle. */
    CHECK(kilix_sweep_circle_arc(kilix_v2(0.0, 200.0), kilix_v2(0.0, -200.0),
                                 10.0, &arc, &hit));
    CHECK(near(hit.point.y, 112.0, 1e-9) && near(hit.normal.y, 1.0, 1e-12));
    CHECK(kilix_sweep_circle_arc(kilix_v2(0.0, 0.0), kilix_v2(0.0, 200.0),
                                 10.0, &arc, &hit));
    CHECK(near(hit.point.y, 88.0, 1e-9) && near(hit.normal.y, -1.0, 1e-12));
    CHECK(!kilix_sweep_circle_arc(kilix_v2(0.0, 0.0), kilix_v2(0.0, -200.0),
                                  10.0, &arc, &hit));
    CHECK(kilix_sweep_circle_arc(kilix_v2(100.0, -50.0), kilix_v2(0.0, 50.0),
                                 10.0, &arc, &hit));
    CHECK(near(hit.point.y, -12.0, 1e-9) && near(hit.normal.y, -1.0, 1e-9));
    for (i = 0; i < 32u; ++i) {
        /* Radial shots from inside at extreme speed never escape the arc. */
        double angle = 0.05 + 3.04 * (double)i / 31.0;
        kilix_vec2 travel = kilix_v2(cos(angle) * 1.0e7, sin(angle) * 1.0e7);
        CHECK(kilix_sweep_circle_arc(kilix_v2(0.0, 0.0), travel, 10.0, &arc, &hit));
        CHECK(near(kilix_v2_length(hit.point), 88.0, 1e-6));
    }
    CHECK(kilix_angle_in_sweep(3.0, 2.0, 2.0) && !kilix_angle_in_sweep(1.0, 2.0, 2.0));
    CHECK(kilix_angle_in_sweep(1.5, 2.0, -1.0) && !kilix_angle_in_sweep(0.5, 2.0, -1.0));
    CHECK(kilix_angle_in_sweep(-3.0, 3.0, 1.0));
    /* Non-finite input is refused. */
    CHECK(!kilix_sweep_circle_capsule(kilix_v2(NAN, 0.0), kilix_v2(0.0, 1.0),
                                      1.0, &wall, &hit) && !hit.hit);
    return true;
}

static bool test_collide2d_penetration_and_response(void)
{
    kilix_taper2d flipper = {{0.0, 0.0}, {100.0, 0.0}, 12.0, 6.0};
    kilix_capsule2d wall = {{0.0, 0.0}, {100.0, 0.0}, 2.0};
    kilix_arc2d arc = {{0.0, 0.0}, 50.0, 0.0, 1.0, 1.0};
    kilix_vec2 normal, contact, v;
    double depth, d;

    /* Taper: distance to the base circle, tip circle, and the flank. */
    d = kilix_taper_distance(kilix_v2(-20.0, 0.0), &flipper, &normal);
    CHECK(near(d, 8.0, 1e-9) && near(normal.x, -1.0, 1e-12));
    d = kilix_taper_distance(kilix_v2(120.0, 0.0), &flipper, &normal);
    CHECK(near(d, 14.0, 1e-9) && near(normal.x, 1.0, 1e-12));
    d = kilix_taper_distance(kilix_v2(50.0, 30.0), &flipper, &normal);
    CHECK(d > 20.0 && d < 22.0 && normal.y > 0.99);
    d = kilix_taper_distance(kilix_v2(50.0, -30.0), &flipper, &normal);
    CHECK(d > 20.0 && d < 22.0 && normal.y < -0.99);
    d = kilix_taper_distance(kilix_v2(10.0, 0.0), &flipper, &normal);
    CHECK(d < 0.0);
    CHECK(kilix_penetration_taper(kilix_v2(50.0, 15.0), 10.0, &flipper, &depth,
                                  &normal, &contact));
    CHECK(depth > 3.0 && depth < 5.0 && normal.y > 0.99 && contact.y > 8.0);
    CHECK(!kilix_penetration_taper(kilix_v2(50.0, 40.0), 10.0, &flipper, NULL,
                                   NULL, NULL));
    CHECK(kilix_penetration_capsule(kilix_v2(50.0, 8.0), 10.0, &wall, &depth, &normal));
    CHECK(near(depth, 4.0, 1e-12) && near(normal.y, 1.0, 1e-12));
    CHECK(kilix_penetration_arc(kilix_v2(cos(0.5) * 47.0, sin(0.5) * 47.0), 4.0,
                                &arc, &depth, &normal));
    CHECK(near(depth, 2.0, 1e-9) && normal.x < 0.0);
    CHECK(kilix_penetration_circle(kilix_v2(3.0, 4.0), 2.0, kilix_v2(0.0, 0.0),
                                   4.0, &depth, &normal));
    CHECK(near(depth, 1.0, 1e-12) && near(normal.x, 0.6, 1e-12));

    /* Elastic reflection, damping, friction, and moving surfaces. */
    v = kilix_collide2d_respond(kilix_v2(3.0, -4.0), kilix_v2(0.0, 1.0),
                                kilix_v2(0.0, 0.0), 1.0, 0.0);
    CHECK(near(v.x, 3.0, 1e-12) && near(v.y, 4.0, 1e-12));
    v = kilix_collide2d_respond(kilix_v2(3.0, -4.0), kilix_v2(0.0, 1.0),
                                kilix_v2(0.0, 0.0), 0.5, 0.0);
    CHECK(near(v.y, 2.0, 1e-12));
    v = kilix_collide2d_respond(kilix_v2(1.0, -4.0), kilix_v2(0.0, 1.0),
                                kilix_v2(0.0, 0.0), 0.0, 1.0);
    CHECK(near(v.x, 0.0, 1e-12) && near(v.y, 0.0, 1e-12));
    v = kilix_collide2d_respond(kilix_v2(0.0, 0.0), kilix_v2(0.0, 1.0),
                                kilix_v2(0.0, 10.0), 0.5, 0.0);
    CHECK(near(v.y, 15.0, 1e-12));
    v = kilix_collide2d_respond(kilix_v2(0.0, 5.0), kilix_v2(0.0, 1.0),
                                kilix_v2(0.0, 0.0), 0.5, 0.2);
    CHECK(v.y == 5.0);
    v = kilix_rotating_point_velocity(kilix_v2(0.0, 0.0), 2.0, kilix_v2(10.0, 0.0));
    CHECK(near(v.x, 0.0, 1e-12) && near(v.y, 20.0, 1e-12));
    return true;
}

static bool test_score_tables(void)
{
    static const char *const names[] = {"KLX", "CAT", "PAW"};
    kilix_score_table table, decoded;
    kilix_initials initials;
    kilixstate_store store;
    kilixstate_options options;
    uint8_t bytes[KILIX_SCORE_TABLE_ENCODED_MAX];
    char directory[] = "/tmp/kilix-game-scores-XXXXXX";
    size_t size = 0;

    kilix_score_table_init(&table, 5u);
    CHECK(table.capacity == 5u && table.count == 0u);
    CHECK(kilix_score_table_rank(&table, 0u) == -1);
    CHECK(kilix_score_table_insert(&table, "abc", 100u, 1u, 2u) == 0);
    CHECK(kilix_score_table_insert(&table, "DEF", 300u, 0u, 0u) == 0);
    CHECK(kilix_score_table_insert(&table, "GHI", 100u, 0u, 0u) == 2);
    CHECK(strcmp(table.entries[1].name, "abc") == 0 &&
          strcmp(table.entries[2].name, "GHI") == 0);
    CHECK(kilix_score_table_insert(&table, "\x01Z  ", 50u, 0u, 0u) == 3);
    CHECK(strcmp(table.entries[3].name, "?Z") == 0);
    CHECK(kilix_score_table_insert(&table, "", 40u, 0u, 0u) == 4);
    CHECK(strcmp(table.entries[4].name, "???") == 0);
    CHECK(kilix_score_table_rank(&table, 40u) == -1);
    CHECK(kilix_score_table_insert(&table, "TOOLONGNAME", 41u, 0u, 0u) == 4);
    CHECK(strcmp(table.entries[4].name, "TOOLONGN") == 0 && table.count == 5u);
    CHECK(kilix_score_table_encode(&table, bytes, sizeof(bytes), &size));
    CHECK(kilix_score_table_decode(bytes, size, &decoded));
    CHECK(memcmp(&decoded.entries, &table.entries, sizeof(table.entries)) == 0);
    CHECK(!kilix_score_table_decode(bytes, size - 1u, &decoded));
    bytes[8 + KILIX_SCORE_ENTRY_ENCODED_SIZE + KILIX_SCORE_NAME_MAX + 7] = 1u; /* unsorted */
    CHECK(!kilix_score_table_decode(bytes, size, &decoded));
    kilix_score_table_init(&table, 4u);
    kilix_score_table_seed(&table, names, 3u, 1000000u, 100000u);
    CHECK(table.count == 4u && table.entries[3].score == 700000u &&
          strcmp(table.entries[3].name, "PAW") == 0);

    CHECK(mkdtemp(directory) != NULL);
    kilixstate_options_init(&options);
    options.app_id = "kilix-scores-test";
    options.filename = "scores.bin";
    options.base_directory = directory;
    CHECK(kilixstate_store_init(&store, &options) == KILIXSTATE_OK);
    CHECK(kilix_score_table_load(&store, &decoded) == KILIXSTATE_NOT_FOUND);
    CHECK(kilix_score_table_save(&store, &table) == KILIXSTATE_OK);
    CHECK(kilix_score_table_load(&store, &decoded) == KILIXSTATE_OK);
    CHECK(decoded.count == 4u && decoded.entries[0].score == 1000000u);
    CHECK(kilixstate_remove(&store) == KILIXSTATE_OK);
    kilixstate_store_close(&store);
    {
        char path[sizeof(directory) + 32u];
        (void)snprintf(path, sizeof(path), "%s/kilix-scores-test", directory);
        (void)rmdir(path);
        (void)rmdir(directory);
    }

    kilix_initials_init(&initials, 3u);
    CHECK(strcmp(initials.text, "AAA") == 0);
    kilix_initials_cycle(&initials, -1);
    CHECK(initials.text[0] == ' ');
    kilix_initials_cycle(&initials, 1);
    kilix_initials_cycle(&initials, 1);
    CHECK(initials.text[0] == 'B');
    kilix_initials_next(&initials);
    CHECK(kilix_initials_type(&initials, 'x'));
    CHECK(!kilix_initials_type(&initials, '#'));
    kilix_initials_back(&initials);
    CHECK(initials.cursor == 1u && initials.text[1] == 'X');
    kilix_initials_next(&initials);
    CHECK(kilix_initials_type(&initials, ' '));
    CHECK(initials.done && strcmp(kilix_initials_name(&initials), "BX") == 0);
    return true;
}

typedef struct pad_probe {
    int buttons;
    int unexpected;
    int write_fd;
    uint8_t control[2];
    int16_t value[2];
} pad_probe;

static bool pad_start(kilix_game_host *host, void *user)
{
    pad_probe *probe = user;
    struct js_event source;
    int descriptors[2] = {-1, -1};

    CHECK(host->gamepads_open);
    CHECK(kittyin_gamepads_set_directory(&host->gamepads,
                                        "/no/such/pad-dir"));
    CHECK(pipe(descriptors) == 0);
    CHECK(kittyin_gamepads_attach_fd(&host->gamepads, 0u, descriptors[0],
                                    "Test Pad", 8u, 11u));
    probe->write_fd = descriptors[1];
    memset(&source, 0, sizeof source);
    source.type = JS_EVENT_BUTTON;
    source.number = 1u;
    source.value = 1;
    CHECK(write(descriptors[1], &source, sizeof source) ==
          (ssize_t)sizeof source);
    source.number = 4u;
    source.value = 0;
    CHECK(write(descriptors[1], &source, sizeof source) ==
          (ssize_t)sizeof source);
    return true;
}

static void pad_event(kilix_game_host *host, void *user,
                      const kittyin_gamepad_event *event)
{
    pad_probe *probe = user;
    (void)host;
    if (event == NULL || event->kind != KITTYIN_GAMEPAD_BUTTON) return;
    if (probe->buttons < 2) {
        probe->control[probe->buttons] = event->control;
        probe->value[probe->buttons] = event->value;
    }
    ++probe->buttons;
}

static void pad_stop(kilix_game_host *host, void *user)
{
    pad_probe *probe = user;
    (void)host;
    if (probe->write_fd >= 0 && close(probe->write_fd) == 0)
        probe->write_fd = -1;
}

static void pad_should_not_run(kilix_game_host *host, void *user,
                               const kittyin_gamepad_event *event)
{
    pad_probe *probe = user;
    (void)host;
    (void)event;
    ++probe->unexpected;
}

static bool test_host_gamepads(void)
{
    kilix_game_host host;
    kilix_game_host_options options;
    kilix_game_host_callbacks callbacks = {0};
    pad_probe probe = {0};
    kilix_test_pty pty;

    probe.write_fd = -1;
    kilix_game_host_options_init(&options);
    CHECK(!options.gamepads);
    options.headless = true;
    options.gamepads = true;
    options.install_signals = false;
    options.idle_sleep_ns = 0;
    options.max_frames = 2u;
    callbacks.gamepad = pad_should_not_run;
    CHECK(kilix_game_host_run(&host, &options, &callbacks, &probe) ==
          EXIT_SUCCESS);
    CHECK(probe.unexpected == 0 && !host.gamepads_open);

    CHECK(kilix_test_pty_open(&pty, 80u, 24u, 640u, 480u));
    kilix_game_host_options_init(&options);
    options.input_fd = pty.slave_fd;
    options.output_fd = pty.slave_fd;
    options.install_signals = false;
    options.idle_sleep_ns = 0;
    options.max_frames = 1u;
    options.gamepads = true;
    options.terminal.framebuffer.probe_graphics = false;
    options.terminal.framebuffer.install_winch_handler = false;
    options.terminal.framebuffer.transport = KITTYFB_TRANSPORT_INLINE;
    options.terminal.framebuffer.min_width = 16u;
    options.terminal.framebuffer.max_width = 16u;
    options.terminal.framebuffer.min_height = 8u;
    options.terminal.framebuffer.max_height = 8u;
    options.terminal.keyboard.probe_timeout_ms = 0;
    memset(&callbacks, 0, sizeof callbacks);
    callbacks.start = pad_start;
    callbacks.gamepad = pad_event;
    callbacks.stop = pad_stop;
    probe = (pad_probe){0};
    probe.write_fd = -1;
    CHECK(kilix_game_host_run(&host, &options, &callbacks, &probe) ==
          EXIT_SUCCESS);
    CHECK(probe.buttons == 2);
    CHECK(probe.control[0] == 1u && probe.value[0] == 1);
    CHECK(probe.control[1] == 4u && probe.value[1] == 0);
    CHECK(!host.gamepads_open);
    CHECK(probe.write_fd == -1);
    kilix_test_pty_close(&pty);
    return true;
}

static void constant_generator(float *dst, size_t frames, void *user)
{
    size_t index;
    int *calls = user;
    if (calls != NULL) ++*calls;
    for (index = 0u; index < frames; ++index) dst[index] = 0.5f;
}

static bool test_audio_generator_bus(void)
{
    kilix_game_audio audio = {0};
    kilix_game_audio_options options;
    char error[160];
    int16_t mixed[4] = {0};
    int calls = 0;

    kilix_game_audio_options_init(&options);
    options.cue_count = 1u;
    options.start_mixer = false;
    CHECK(kilix_game_audio_init(&audio, &options, error, sizeof error));
    CHECK(!kilix_game_audio_set_generator(
        &audio, constant_generator, &calls, KILIX_GAME_AUDIO_BUS_MUSIC));
    kilix_game_audio_shutdown(&audio);

    kilix_game_audio_options_init(&options);
    options.cue_count = 1u;
    options.mixer.offline = true;
    options.mixer.soft_clip = false;
    options.mixer.sample_rate = 44100u;
    options.require_mixer = true;
    CHECK(kilix_game_audio_init(&audio, &options, error, sizeof error));
    CHECK(kilix_game_audio_is_running(&audio));
    CHECK(!kilix_game_audio_set_generator(
        &audio, constant_generator, &calls, KILIX_GAME_AUDIO_BUS_COUNT));
    CHECK(!kilix_game_audio_set_generator(NULL, constant_generator, &calls,
                                         KILIX_GAME_AUDIO_BUS_MUSIC));
    kilix_game_audio_set_bus(&audio, KILIX_GAME_AUDIO_BUS_MASTER, 0.5f);
    kilix_game_audio_set_bus(&audio, KILIX_GAME_AUDIO_BUS_MUSIC, 0.5f);
    CHECK(kilix_game_audio_set_generator(
        &audio, constant_generator, &calls, KILIX_GAME_AUDIO_BUS_MUSIC));
    pcmmix_mix_block(&audio.mixer, mixed, 4u);
    CHECK(calls == 1);
    /* 0.5 generator * 0.5 master * 0.5 music = 0.125 -> 4096. */
    CHECK(mixed[0] == 4096 && mixed[3] == 4096);
    kilix_game_audio_fade_bus(&audio, KILIX_GAME_AUDIO_BUS_MUSIC, 0.0f, 1.0f);
    kilix_game_audio_update(&audio, 0.5f);
    CHECK(kilix_game_audio_bus_gain(&audio, KILIX_GAME_AUDIO_BUS_MUSIC) >
              0.24f &&
          kilix_game_audio_bus_gain(&audio, KILIX_GAME_AUDIO_BUS_MUSIC) <
              0.26f);
    calls = 0;
    pcmmix_mix_block(&audio.mixer, mixed, 4u);
    CHECK(calls == 1);
    /* 0.5 * 0.5 * 0.25 = 0.0625 -> 2048. The generator still runs. */
    CHECK(mixed[0] == 2048 && mixed[3] == 2048);
    kilix_game_audio_set_bus(&audio, KILIX_GAME_AUDIO_BUS_MUSIC, 0.0f);
    calls = 0;
    pcmmix_mix_block(&audio.mixer, mixed, 4u);
    CHECK(calls == 1 && mixed[0] == 0 && mixed[3] == 0);
    CHECK(kilix_game_audio_set_generator(
        &audio, NULL, NULL, KILIX_GAME_AUDIO_BUS_MUSIC));
    calls = 0;
    pcmmix_mix_block(&audio.mixer, mixed, 4u);
    CHECK(calls == 0 && mixed[0] == 0);
    kilix_game_audio_shutdown(&audio);
    return true;
}

int main(void)
{
    if (!test_fixed_step() || !test_clock_validation_and_sleep() ||
        !test_state_codec_embedding() ||
        !test_pty_and_golden_helpers() ||
        !test_runtime_host_and_signals() ||
        !test_runtime_failure_paths() ||
        !test_host_gamepads() ||
        !test_crash_signals() ||
        !test_data_root_from_executable() ||
        !test_audio_validation() ||
        !test_audio_generator_bus() ||
        !test_audio_cli_and_golden() ||
        !test_policy_forward_and_helpers() ||
        !test_policy_full_width() ||
        !test_policy_rejects_damage() ||
        !test_collide2d_sweeps() ||
        !test_collide2d_penetration_and_response() ||
        !test_score_tables()) return EXIT_FAILURE;
    (void)puts("ok: kilix-game-kit");
    return EXIT_SUCCESS;
}

#include "voice_service.h"

#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void write_cmd(const char *path, const char *text)
{
    FILE *fp = fopen(path, "w");
    assert(fp != NULL);
    fputs(text, fp);
    fputc('\n', fp);
    fclose(fp);
}

static void read_led(const char *path, char *state, char *num)
{
    int fd = open(path, O_RDONLY);
    char buf[2] = { 0, 0 };
    assert(fd >= 0);
    assert(read(fd, buf, 2) == 2);
    close(fd);
    *state = buf[0];
    *num = buf[1];
}

int main(void)
{
    voice_config_t cfg;
    voice_state_t s;
    char st, num;
    int i;

    unlink("/tmp/voice_test_led");
    unlink("/tmp/voice_test_cmd");
    {
        int fd = open("/tmp/voice_test_led", O_WRONLY | O_CREAT, 0644);
        assert(fd >= 0);
        close(fd);
    }

    memset(&cfg, 0, sizeof(cfg));
    cfg.enable = 1;
    cfg.source = VOICE_SRC_FILE;
    cfg.led_num = 9;
    snprintf(cfg.led_dev, sizeof(cfg.led_dev), "/tmp/voice_test_led");
    snprintf(cfg.file_path, sizeof(cfg.file_path), "/tmp/voice_test_cmd");

    assert(voice_service_start(&cfg) == 0);

    write_cmd("/tmp/voice_test_cmd", "OPEN");
    for (i = 0; i < 20; i++) {
        usleep(100000);
        voice_service_snapshot(&s);
        if (s.on == 1 && s.valid) break;
    }
    assert(s.on == 1 && s.valid == 1);
    read_led("/tmp/voice_test_led", &st, &num);
    assert(st == 1 && num == 9);
    printf("open ok: state=%d valid=%d last=%s\n", s.on, s.valid, s.last_cmd);

    write_cmd("/tmp/voice_test_cmd", "CLOSE");
    for (i = 0; i < 20; i++) {
        usleep(100000);
        voice_service_snapshot(&s);
        if (s.on == 0 && s.valid) break;
    }
    assert(s.on == 0 && s.valid == 1);
    read_led("/tmp/voice_test_led", &st, &num);
    assert(st == 0 && num == 9);
    printf("close ok: state=%d valid=%d last=%s\n", s.on, s.valid, s.last_cmd);

    write_cmd("/tmp/voice_test_cmd", "TOGGLE");
    for (i = 0; i < 20; i++) {
        usleep(100000);
        voice_service_snapshot(&s);
        if (s.on == 1 && s.valid) break;
    }
    assert(s.on == 1 && s.valid == 1);
    printf("toggle ok: state=%d valid=%d last=%s\n", s.on, s.valid, s.last_cmd);

    voice_service_stop();
    printf("voice tests done\n");
    return 0;
}

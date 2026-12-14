#include "voice_service.h"

#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void touch(const char *path)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    char buf[160];
    assert(fd >= 0);
    memset(buf, 0x55, sizeof(buf));
    assert(write(fd, buf, sizeof(buf)) == (ssize_t)sizeof(buf));
    close(fd);
}

int main(void)
{
    voice_config_t cfg;
    voice_state_t s;
    int i;

    touch("/tmp/msc_src.pcm");
    unlink("/tmp/msc_test.pcm");
    unlink("/tmp/msc_led");
    {
        int fd = open("/tmp/msc_led", O_WRONLY | O_CREAT, 0644);
        assert(fd >= 0);
        close(fd);
    }

    memset(&cfg, 0, sizeof(cfg));
    cfg.enable = 1;
    cfg.source = VOICE_SRC_MSC;
    cfg.led_num = 9;
    cfg.msc_port = 15432;
    cfg.msc_id_on = 50;
    cfg.msc_id_off = 51;
    snprintf(cfg.msc_ip, sizeof(cfg.msc_ip), "127.0.0.1");
    snprintf(cfg.led_dev, sizeof(cfg.led_dev), "/tmp/msc_led");
    snprintf(cfg.native_pcm, sizeof(cfg.native_pcm), "/tmp/msc_test.pcm");
    snprintf(cfg.msc_pcm, sizeof(cfg.msc_pcm), "/tmp/msc_mono.raw");
    snprintf(cfg.arecord_cmd, sizeof(cfg.arecord_cmd),
             "cp /tmp/msc_src.pcm /tmp/msc_test.pcm");

    assert(voice_service_start(&cfg) == 0);
    usleep(200000);

    assert(voice_service_trigger() == 0);
    for (i = 0; i < 50; i++) {
        usleep(100000);
        voice_service_snapshot(&s);
        if (s.on == 1 && s.valid) break;
    }
    assert(s.on == 1 && s.valid == 1);
    printf("msc id=50 -> LED on: %s\n", s.last_cmd);

    assert(voice_service_trigger() == 0);
    for (i = 0; i < 50; i++) {
        usleep(100000);
        voice_service_snapshot(&s);
        if (s.on == 0 && s.valid) break;
    }
    assert(s.on == 0 && s.valid == 1);
    printf("msc id=51 -> LED off: %s\n", s.last_cmd);

    voice_service_stop();
    printf("msc voice test done\n");
    return 0;
}

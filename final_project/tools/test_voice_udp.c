#include "voice_service.h"

#include <assert.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static void send_udp(int port, const char *msg)
{
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in to;
    assert(fd >= 0);
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_port = htons((uint16_t)port);
    inet_pton(AF_INET, "127.0.0.1", &to.sin_addr);
    assert(sendto(fd, msg, strlen(msg), 0, (struct sockaddr *)&to, sizeof(to)) > 0);
    close(fd);
}

int main(void)
{
    voice_config_t cfg;
    voice_state_t s;
    int i;

    unlink("/tmp/voice_udp_led");
    {
        int fd = open("/tmp/voice_udp_led", O_WRONLY | O_CREAT, 0644);
        assert(fd >= 0);
        close(fd);
    }

    memset(&cfg, 0, sizeof(cfg));
    cfg.enable = 1;
    cfg.source = VOICE_SRC_UDP;
    cfg.udp_port = 19000;
    cfg.led_num = 9;
    snprintf(cfg.led_dev, sizeof(cfg.led_dev), "/tmp/voice_udp_led");
    assert(voice_service_start(&cfg) == 0);
    usleep(300000);

    send_udp(19000, "OPEN");
    for (i = 0; i < 20; i++) {
        usleep(100000);
        voice_service_snapshot(&s);
        if (s.on == 1 && s.valid) break;
    }
    assert(s.on == 1 && s.valid == 1);
    printf("udp open ok: %s\n", s.last_cmd);

    send_udp(19000, "关灯");
    for (i = 0; i < 20; i++) {
        usleep(100000);
        voice_service_snapshot(&s);
        if (s.on == 0 && s.valid) break;
    }
    assert(s.on == 0 && s.valid == 1);
    printf("udp close ok: %s\n", s.last_cmd);

    voice_service_stop();
    printf("udp voice test done\n");
    return 0;
}

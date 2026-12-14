#include "weather_service.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    weather_config_t cfg;
    weather_info_t w;
    int i;

    if (argc < 2) {
        printf("usage: %s <seniverse-key>\n", argv[0]);
        return 1;
    }

    memset(&cfg, 0, sizeof(cfg));
    cfg.enable = 1;
    cfg.refresh_min = 30;
    snprintf(cfg.city, sizeof(cfg.city), "hangzhou");
    snprintf(cfg.key, sizeof(cfg.key), "%s", argv[1]);
    snprintf(cfg.cache_path, sizeof(cfg.cache_path), "res/cache/weather_test.txt");

    if (weather_service_start(&cfg) != 0) {
        printf("start failed\n");
        return 1;
    }

    for (i = 0; i < 40; i++) {
        usleep(100000);
        weather_service_snapshot(&w);
        if (w.valid) {
            break;
        }
    }

    weather_service_snapshot(&w);
    printf("valid=%d city=%s text=%s temp=%d high=%d low=%d tomorrow=%s %d~%d err=%s\n",
           w.valid, w.city, w.text, w.temp, w.high, w.low,
           w.tomorrow_text, w.tomorrow_low, w.tomorrow_high, w.err);

    weather_service_stop();
    return w.valid ? 0 : 2;
}

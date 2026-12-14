#include "loc_service.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    loc_config_t cfg;
    loc_info_t loc;
    int i;

    if (argc < 3) {
        printf("usage: %s <gateway> <appcode>\n", argv[0]);
        return 1;
    }

    memset(&cfg, 0, sizeof(cfg));
    cfg.enable = 1;
    cfg.use_api = 1;
    snprintf(cfg.gateway, sizeof(cfg.gateway), "%s", argv[1]);
    snprintf(cfg.appcode, sizeof(cfg.appcode), "%s", argv[2]);
    snprintf(cfg.imei, sizeof(cfg.imei), "868124081390014");
    snprintf(cfg.wifi_iface, sizeof(cfg.wifi_iface), "wlan0");
    cfg.min_interval_sec = 60;
    snprintf(cfg.cache_path, sizeof(cfg.cache_path), "res/cache/loc_api_test.txt");

    if (loc_service_start(&cfg) != 0) {
        printf("start failed\n");
        return 1;
    }

    for (i = 0; i < 200; i++) {
        usleep(100000);
        loc_service_snapshot(&loc);
        if (loc.valid && loc.source == 1) {
            break;
        }
    }

    loc_service_snapshot(&loc);
    printf("valid=%d source=%d lat=%.5f lon=%.5f acc=%d addr=%s err=%s\n",
           loc.valid, loc.source, loc.lat, loc.lon, loc.accuracy,
           loc.address, loc.err);

    loc_service_stop();
    return (loc.valid && loc.source == 1) ? 0 : 2;
}

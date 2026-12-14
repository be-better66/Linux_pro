#include "loc_service.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(void)
{
    loc_config_t cfg;
    loc_info_t loc;
    int i;

    memset(&cfg, 0, sizeof(cfg));
    cfg.enable = 1;
    cfg.use_api = 0;
    cfg.use_bridge = 1;
    cfg.bridge_port = 8090;
    snprintf(cfg.bridge_host, sizeof(cfg.bridge_host), "127.0.0.1");
    snprintf(cfg.bridge_path, sizeof(cfg.bridge_path), "/loc");
    cfg.min_interval_sec = 60;
    snprintf(cfg.cache_path, sizeof(cfg.cache_path), "res/cache/loc_bridge_test.txt");

    if (loc_service_start(&cfg) != 0) {
        printf("start failed\n");
        return 1;
    }
    for (i = 0; i < 40; i++) {
        usleep(100000);
        loc_service_snapshot(&loc);
        if (loc.valid) {
            break;
        }
    }
    loc_service_snapshot(&loc);
    printf("valid=%d source=%d lat=%.5f lon=%.5f addr=%s err=%s\n",
           loc.valid, loc.source, loc.lat, loc.lon, loc.address, loc.err);
    loc_service_stop();
    return loc.valid ? 0 : 2;
}

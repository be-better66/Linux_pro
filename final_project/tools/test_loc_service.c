#include "loc_service.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char *JSON =
    "{\"code\":200,\"msg\":\"成功\",\"data\":{"
    "\"error\":0,\"type\":2,\"location\":\"120.1551,30.2741\","
    "\"radius\":30,\"province\":\"浙江省\",\"city\":\"杭州市\","
    "\"district\":\"西湖区\",\"road\":\"文三路\",\"poi\":\"某大厦\"}}";

static const char *SCAN =
    "bssid / frequency / signal level / flags / ssid\n"
    "aa:bb:cc:dd:ee:01 2412 -40 [WPA2-PSK-CCMP][ESS] HomeAP\n"
    "aa:bb:cc:dd:ee:02 2437 -55 [WPA2-PSK-CCMP][ESS] CMCC\n";

int main(void)
{
    loc_info_t l;
    loc_config_t c;
    char macs[1024];
    int count = 0;

    memset(&l, 0, sizeof(l));
    assert(loc_parse_json(JSON, &l) == 0);
    assert(l.valid == 1);
    assert(l.lat > 30.27 && l.lat < 30.28);
    assert(l.lon > 120.15 && l.lon < 120.16);
    assert(l.accuracy == 30);
    assert(strstr(l.address, "杭州市") != NULL);
    assert(strstr(l.address, "文三路") != NULL);
    printf("json ok: %.5f,%.5f ±%dm %s\n", l.lat, l.lon, l.accuracy, l.address);

    assert(loc_parse_scan_text(SCAN, macs, sizeof(macs), &count) == 0);
    assert(count == 2);
    assert(strstr(macs, "aa:bb:cc:dd:ee:01") != NULL);
    printf("scan ok: %d AP\n%s\n", count, macs);

    memset(&c, 0, sizeof(c));
    c.enable = 1;
    c.use_api = 0;
    c.fixed_lat = 30.2741;
    c.fixed_lon = 120.1551;
    c.min_interval_sec = 60;
    snprintf(c.imei, sizeof(c.imei), "GEC6818-0001");
    snprintf(c.wifi_iface, sizeof(c.wifi_iface), "wlan0");
    snprintf(c.cache_path, sizeof(c.cache_path), "res/cache/loc_test.txt");

    assert(loc_service_start(&c) == 0);
    usleep(200000);
    memset(&l, 0, sizeof(l));
    loc_service_snapshot(&l);
    assert(l.valid == 1);
    assert(l.source == 2);
    printf("fixed ok: %.4f,%.4f %s\n", l.lat, l.lon, l.address);
    loc_service_stop();

    printf("loc tests done\n");
    return 0;
}

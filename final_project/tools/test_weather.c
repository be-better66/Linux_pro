#include "net_http.h"
#include "weather_service.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char *NOW_JSON =
    "{\"results\":[{\"location\":{\"name\":\"杭州\"},"
    "\"now\":{\"text\":\"小雨\",\"code\":\"13\",\"temperature\":\"26\"}}]}";

static const char *DAILY_JSON =
    "{\"results\":[{\"daily\":["
    "{\"date\":\"2026-12-07\",\"text_day\":\"小雨\",\"high\":\"26\",\"low\":\"9\"},"
    "{\"date\":\"2026-12-08\",\"text_day\":\"多云\",\"high\":\"14\",\"low\":\"7\"}]}]}";

int main(int argc, char **argv)
{
    weather_info_t w;

    memset(&w, 0, sizeof(w));
    assert(weather_parse_now_json(NOW_JSON, &w) == 0);
    assert(strcmp(w.city, "杭州") == 0);
    assert(strcmp(w.text, "小雨") == 0);
    assert(w.temp == 26);

    assert(weather_parse_daily_json(DAILY_JSON, &w) == 0);
    assert(w.high == 26 && w.low == 9);
    assert(strcmp(w.tomorrow_text, "多云") == 0);
    assert(w.tomorrow_high == 14 && w.tomorrow_low == 7);

    printf("parser ok: %s %s %dC, %d~%dC, tomorrow %s %d~%dC\n",
           w.city, w.text, w.temp, w.low, w.high,
           w.tomorrow_text, w.tomorrow_low, w.tomorrow_high);

    if (argc > 1) {
        char url[512];
        http_resp_t r;

        snprintf(url, sizeof(url),
                 "http://api.seniverse.com/v3/weather/now.json"
                 "?key=%s&location=hangzhou&language=zh-Hans&unit=c",
                 argv[1]);
        if (http_get(url, NULL, 8000, &r) == 0) {
            printf("http %d, %d bytes\n", r.status, r.body_len);
            if (r.status == 200) {
                weather_info_t live;
                memset(&live, 0, sizeof(live));
                if (weather_parse_now_json(r.body, &live) == 0) {
                    printf("live  : %s %s %dC\n", live.city, live.text, live.temp);
                }
            }
            http_resp_free(&r);
        } else {
            printf("http failed: %s\n", r.error);
        }
    }

    printf("weather tests done\n");
    return 0;
}

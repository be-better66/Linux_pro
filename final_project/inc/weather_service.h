#ifndef __WEATHER_SERVICE_H__
#define __WEATHER_SERVICE_H__

typedef struct {
    int  enable;
    char city[64];
    int  refresh_min;
    char key[128];
    char cache_path[256];
} weather_config_t;

typedef struct {
    int  valid;
    char city[32];
    char text[32];
    int  temp;
    int  high;
    int  low;
    char tomorrow_text[32];
    int  tomorrow_low;
    int  tomorrow_high;
    long long updated_ms;
    unsigned int seq;      /* 每次数据/错误变化 +1，供 UI 判断是否需要重绘 */
    char err[96];
} weather_info_t;

int  weather_service_start(const weather_config_t *cfg);
void weather_service_stop(void);
void weather_service_snapshot(weather_info_t *out);
void weather_service_refresh(void);

/* 单元测试用 */
int weather_parse_now_json(const char *json, weather_info_t *out);
int weather_parse_daily_json(const char *json, weather_info_t *out);

#endif

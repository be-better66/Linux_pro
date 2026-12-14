#include "weather_service.h"
#include "net_http.h"
#include "log.h"

#include "cJSON.h"

#include <ctype.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <sys/stat.h>
#include <sys/time.h>

static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  s_cond = PTHREAD_COND_INITIALIZER;
static pthread_t       s_tid;
static volatile int    s_running;
static int             s_refresh;
static weather_info_t  s_info;
static weather_config_t s_cfg;

static long long now_ms(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (long long)tv.tv_sec * 1000LL + (long long)(tv.tv_usec / 1000);
}

static void jstr(const cJSON *obj, const char *name, char *buf, int size)
{
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, name);
    if (cJSON_IsString(it) && it->valuestring != NULL) {
        snprintf(buf, (size_t)size, "%s", it->valuestring);
    }
}

static int jint(const cJSON *obj, const char *name)
{
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, name);
    if (cJSON_IsString(it) && it->valuestring != NULL) {
        return atoi(it->valuestring);
    }
    if (cJSON_IsNumber(it)) {
        return it->valueint;
    }
    return 0;
}

int weather_parse_now_json(const char *json, weather_info_t *out)
{
    cJSON *root;
    cJSON *results;
    cJSON *a;
    cJSON *loc;
    cJSON *now;

    if (json == NULL || out == NULL) {
        return -1;
    }
    root = cJSON_Parse(json);
    if (root == NULL) {
        return -1;
    }
    results = cJSON_GetObjectItemCaseSensitive(root, "results");
    a = cJSON_IsArray(results) ? cJSON_GetArrayItem(results, 0) : NULL;
    loc = a ? cJSON_GetObjectItemCaseSensitive(a, "location") : NULL;
    now = a ? cJSON_GetObjectItemCaseSensitive(a, "now") : NULL;

    if (loc == NULL || now == NULL) {
        cJSON_Delete(root);
        return -1;
    }

    jstr(loc, "name", out->city, sizeof(out->city));
    jstr(now, "text", out->text, sizeof(out->text));
    out->temp = jint(now, "temperature");
    cJSON_Delete(root);
    return 0;
}

int weather_parse_daily_json(const char *json, weather_info_t *out)
{
    cJSON *root;
    cJSON *results;
    cJSON *a;
    cJSON *daily;
    cJSON *d0;
    cJSON *d1;

    if (json == NULL || out == NULL) {
        return -1;
    }
    root = cJSON_Parse(json);
    if (root == NULL) {
        return -1;
    }
    results = cJSON_GetObjectItemCaseSensitive(root, "results");
    a = cJSON_IsArray(results) ? cJSON_GetArrayItem(results, 0) : NULL;
    daily = a ? cJSON_GetObjectItemCaseSensitive(a, "daily") : NULL;
    d0 = cJSON_IsArray(daily) ? cJSON_GetArrayItem(daily, 0) : NULL;
    d1 = cJSON_IsArray(daily) ? cJSON_GetArrayItem(daily, 1) : NULL;

    if (d0 == NULL) {
        cJSON_Delete(root);
        return -1;
    }

    out->high = jint(d0, "high");
    out->low = jint(d0, "low");
    if (d1 != NULL) {
        jstr(d1, "text_day", out->tomorrow_text, sizeof(out->tomorrow_text));
        out->tomorrow_high = jint(d1, "high");
        out->tomorrow_low = jint(d1, "low");
    }
    cJSON_Delete(root);
    return 0;
}

static void url_encode(const char *src, char *dst, int size)
{
    static const char *hex = "0123456789ABCDEF";
    int n = 0;
    const unsigned char *p = (const unsigned char *)src;

    while (*p != '\0' && n < size - 4) {
        unsigned char c = *p++;
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            dst[n++] = (char)c;
        } else {
            dst[n++] = '%';
            dst[n++] = hex[(c >> 4) & 0x0F];
            dst[n++] = hex[c & 0x0F];
        }
    }
    dst[n] = '\0';
}

static void load_cache(void)
{
    FILE *fp;
    char line[512];
    weather_info_t t;
    long long updated = 0;
    int n;

    fp = fopen(s_cfg.cache_path, "r");
    if (fp == NULL) {
        return;
    }
    if (fgets(line, sizeof(line), fp) == NULL) {
        fclose(fp);
        return;
    }
    fclose(fp);

    memset(&t, 0, sizeof(t));
    n = sscanf(line, "%31[^|]|%31[^|]|%d|%d|%d|%31[^|]|%d|%d|%lld",
               t.city, t.text, &t.temp, &t.high, &t.low,
               t.tomorrow_text, &t.tomorrow_low, &t.tomorrow_high, &updated);
    if (n >= 8) {
        t.valid = 1;
        t.updated_ms = updated;
        t.seq = 1;
        pthread_mutex_lock(&s_lock);
        s_info = t;
        pthread_mutex_unlock(&s_lock);
        log_info("[weather] 读取缓存: %s %s %dC", t.city, t.text, t.temp);
    }
}

static void save_cache(const weather_info_t *info)
{
    FILE *fp;
    char tmp[300];
    char dir[256];
    char *slash;

    snprintf(tmp, sizeof(tmp), "%s.tmp", s_cfg.cache_path);
    fp = fopen(tmp, "w");
    if (fp == NULL) {
        snprintf(dir, sizeof(dir), "%s", s_cfg.cache_path);
        slash = strrchr(dir, '/');
        if (slash != NULL) {
            *slash = '\0';
            mkdir(dir, 0755);
            fp = fopen(tmp, "w");
        }
    }
    if (fp == NULL) {
        return;
    }
    fprintf(fp, "%s|%s|%d|%d|%d|%s|%d|%d|%lld\n",
            info->city, info->text, info->temp, info->high, info->low,
            info->tomorrow_text, info->tomorrow_low, info->tomorrow_high,
            info->updated_ms);
    fclose(fp);
    rename(tmp, s_cfg.cache_path);
}

static void fetch_once(void)
{
    char city[192];
    char url[640];
    http_resp_t resp;
    weather_info_t t;

    if (s_cfg.key[0] == '\0') {
        pthread_mutex_lock(&s_lock);
        snprintf(s_info.err, sizeof(s_info.err), "未配置 weather_key");
        s_info.seq++;
        pthread_mutex_unlock(&s_lock);
        return;
    }

    url_encode(s_cfg.city, city, sizeof(city));
    memset(&t, 0, sizeof(t));
    snprintf(t.city, sizeof(t.city), "%.31s", s_cfg.city);

    snprintf(url, sizeof(url),
             "http://api.seniverse.com/v3/weather/now.json"
             "?key=%s&location=%s&language=zh-Hans&unit=c",
             s_cfg.key, city);
    if (http_get(url, NULL, 8000, &resp) != 0) {
        pthread_mutex_lock(&s_lock);
        snprintf(s_info.err, sizeof(s_info.err), "%.95s", resp.error);
        s_info.seq++;
        pthread_mutex_unlock(&s_lock);
        log_warn("[weather] 实况失败: %s", resp.error);
        http_resp_free(&resp);
        return;
    }
    if (resp.status != 200 || weather_parse_now_json(resp.body, &t) != 0) {
        pthread_mutex_lock(&s_lock);
        snprintf(s_info.err, sizeof(s_info.err), "实况解析失败 (HTTP %d)", resp.status);
        s_info.seq++;
        pthread_mutex_unlock(&s_lock);
        log_warn("[weather] 实况解析失败 HTTP %d", resp.status);
        http_resp_free(&resp);
        return;
    }
    http_resp_free(&resp);

    snprintf(url, sizeof(url),
             "http://api.seniverse.com/v3/weather/daily.json"
             "?key=%s&location=%s&language=zh-Hans&unit=c&start=0&days=2",
             s_cfg.key, city);
    if (http_get(url, NULL, 8000, &resp) == 0) {
        if (resp.status == 200) {
            weather_parse_daily_json(resp.body, &t);
        }
        http_resp_free(&resp);
    }

    t.valid = 1;
    t.updated_ms = now_ms();
    t.err[0] = '\0';

    pthread_mutex_lock(&s_lock);
    t.seq = s_info.seq + 1;
    s_info = t;
    pthread_mutex_unlock(&s_lock);

    save_cache(&t);
    log_info("[weather] %s %s %dC, %d~%dC, 明天 %s %d~%dC",
             t.city, t.text, t.temp, t.low, t.high,
             t.tomorrow_text, t.tomorrow_low, t.tomorrow_high);
}

static void *weather_thread(void *arg)
{
    (void)arg;
    while (s_running) {
        fetch_once();

        pthread_mutex_lock(&s_lock);
        if (s_running) {
            struct timespec ts;
            struct timeval tv;
            int mins = s_cfg.refresh_min;
            if (mins <= 0) {
                mins = 30;
            }
            gettimeofday(&tv, NULL);
            ts.tv_sec = tv.tv_sec + (time_t)mins * 60;
            ts.tv_nsec = (long)tv.tv_usec * 1000L;
            while (s_running && !s_refresh) {
                if (pthread_cond_timedwait(&s_cond, &s_lock, &ts) == ETIMEDOUT) {
                    break;
                }
            }
            s_refresh = 0;
        }
        pthread_mutex_unlock(&s_lock);
    }
    return NULL;
}

int weather_service_start(const weather_config_t *cfg)
{
    pthread_attr_t attr;

    if (cfg == NULL) {
        return -1;
    }
    if (s_running) {
        return 0;
    }

    memset(&s_info, 0, sizeof(s_info));
    memset(&s_cfg, 0, sizeof(s_cfg));
    s_cfg.enable = cfg->enable;
    s_cfg.refresh_min = cfg->refresh_min;
    snprintf(s_cfg.city, sizeof(s_cfg.city), "%s", cfg->city);
    snprintf(s_cfg.key, sizeof(s_cfg.key), "%s", cfg->key);
    snprintf(s_cfg.cache_path, sizeof(s_cfg.cache_path), "%s", cfg->cache_path);

    if (!s_cfg.enable) {
        log_info("[weather] 未启用");
        return 0;
    }

    load_cache();

    s_running = 1;
    s_refresh = 0;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 256 * 1024);
    if (pthread_create(&s_tid, &attr, weather_thread, NULL) != 0) {
        s_running = 0;
        pthread_attr_destroy(&attr);
        log_error("[weather] 线程创建失败");
        return -1;
    }
    pthread_attr_destroy(&attr);

    log_info("[weather] 启动: city=%s, %d min, cache=%s",
             s_cfg.city, s_cfg.refresh_min, s_cfg.cache_path);
    return 0;
}

void weather_service_stop(void)
{
    if (!s_running) {
        return;
    }
    s_running = 0;
    pthread_mutex_lock(&s_lock);
    pthread_cond_broadcast(&s_cond);
    pthread_mutex_unlock(&s_lock);
    pthread_join(s_tid, NULL);
    log_info("[weather] 停止");
}

void weather_service_snapshot(weather_info_t *out)
{
    if (out == NULL) {
        return;
    }
    pthread_mutex_lock(&s_lock);
    *out = s_info;
    pthread_mutex_unlock(&s_lock);
}

void weather_service_refresh(void)
{
    pthread_mutex_lock(&s_lock);
    s_refresh = 1;
    pthread_cond_signal(&s_cond);
    pthread_mutex_unlock(&s_lock);
}

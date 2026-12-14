#define _GNU_SOURCE
#include "time_sync.h"

#include "cJSON.h"
#include "log.h"
#include "net_http.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

static time_sync_config_t s_cfg;
static pthread_t           s_thread;
static int                 s_running;
static int                 s_started;

static int parse_beijing(const char *json, time_t *utc_out)
{
    cJSON *root;
    cJSON *item;
    int    Y, M, D, h, m, s;
    struct tm tm;

    root = cJSON_Parse(json);
    if (root == NULL) {
        return -1;
    }
    item = cJSON_GetObjectItem(root, "beijing");
    if (item == NULL || !cJSON_IsString(item) || item->valuestring == NULL) {
        cJSON_Delete(root);
        return -1;
    }
    if (sscanf(item->valuestring, "%d-%d-%d %d:%d:%d",
               &Y, &M, &D, &h, &m, &s) != 6) {
        cJSON_Delete(root);
        return -1;
    }
    memset(&tm, 0, sizeof(tm));
    tm.tm_year = Y - 1900;
    tm.tm_mon  = M - 1;
    tm.tm_mday = D;
    tm.tm_hour = h;
    tm.tm_min  = m;
    tm.tm_sec  = s;

    /* 返回的是北京墙上时间；换成 UTC epoch。 */
    *utc_out = timegm(&tm) - 8 * 3600;
    cJSON_Delete(root);
    return 0;
}

static int sync_once(void)
{
    char        url[256];
    char        hdr[128];
    http_resp_t resp;
    time_t      utc;

    if (s_cfg.appcode[0] == 0) {
        log_warn("[time] 未配置 time_appcode，跳过校时");
        return -1;
    }

    snprintf(url, sizeof(url), "http://%s%s", s_cfg.gateway, s_cfg.path);
    snprintf(hdr, sizeof(hdr), "Authorization: APPCODE %s\r\n", s_cfg.appcode);

    memset(&resp, 0, sizeof(resp));
    if (http_get(url, hdr, 8000, &resp) != 0 || resp.status != 200) {
        log_warn("[time] 校时请求失败: %s (HTTP %d)",
                 resp.error[0] ? resp.error : "no response", resp.status);
        http_resp_free(&resp);
        return -1;
    }
    if (parse_beijing(resp.body, &utc) != 0) {
        log_warn("[time] 时间 JSON 解析失败");
        http_resp_free(&resp);
        return -1;
    }

    {
        struct timeval tv;
        tv.tv_sec  = utc;
        tv.tv_usec = 0;
        if (settimeofday(&tv, NULL) != 0) {
            log_warn("[time] settimeofday 失败（需要 root）");
            http_resp_free(&resp);
            return -1;
        }
    }

    {
        char buf[32];
        time_t now = time(NULL);
        struct tm lt;
        localtime_r(&now, &lt);
        strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &lt);
        log_info("[time] 北京时间已校准: %s", buf);
    }
    http_resp_free(&resp);
    return 0;
}

static void *time_thread(void *arg)
{
    int interval = s_cfg.interval_sec > 0 ? s_cfg.interval_sec : 21600;

    (void)arg;
    sync_once();
    while (s_running) {
        int slept = 0;
        while (s_running && slept < interval) {
            sleep(1);
            slept++;
        }
        if (!s_running) {
            break;
        }
        sync_once();
    }
    return NULL;
}

int time_sync_start(const time_sync_config_t *cfg)
{
    if (cfg == NULL || !cfg->enable) {
        return 0;
    }
    if (s_started) {
        return 0;
    }

    memset(&s_cfg, 0, sizeof(s_cfg));
    s_cfg = *cfg;
    if (s_cfg.interval_sec <= 0) {
        s_cfg.interval_sec = 21600;
    }

    /* 板子 rootfs 通常是 UTC，强制按北京时间显示。 */
    setenv("TZ", "CST-8", 1);
    tzset();

    s_running = 1;
    if (pthread_create(&s_thread, NULL, time_thread, NULL) != 0) {
        s_running = 0;
        log_warn("[time] 校时线程创建失败");
        return -1;
    }
    s_started = 1;
    log_info("[time] 服务启动: %s%s 每 %d 秒",
             s_cfg.gateway, s_cfg.path, s_cfg.interval_sec);
    return 0;
}

void time_sync_stop(void)
{
    if (!s_started) {
        return;
    }
    s_running = 0;
    pthread_join(s_thread, NULL);
    s_started = 0;
}

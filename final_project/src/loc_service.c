#include "loc_service.h"
#include "http.h"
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
static loc_info_t      s_info;
static loc_config_t    s_cfg;
static long long       s_last_refresh_ms;

static long long now_ms(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (long long)tv.tv_sec * 1000LL + (long long)(tv.tv_usec / 1000);
}

const char *loc_source_name(int source)
{
    switch (source) {
    case 1: return "API";
    case 2: return "FIXED";
    case 3: return "CACHE";
    default: return "--";
    }
}

static void sanitize(char *s)
{
    char *p = s;
    while (*p != '\0') {
        if (*p == '|' || *p == ',' || *p == '\r' || *p == '\n') {
            *p = '_';
        }
        p++;
    }
}

static int append_ap(char *macs, int size, int *len, int *count,
                     const char *bssid, int signal, const char *ssid)
{
    char clean[64];
    int need;

    if (*count >= 30) {
        return 0;
    }
    snprintf(clean, sizeof(clean), "%s", ssid ? ssid : "AP");
    sanitize(clean);

    need = snprintf(macs + *len, (size_t)(size - *len), "%s%s,%d,%s,0",
                    (*count > 0) ? "|" : "", bssid, signal, clean);
    if (need <= 0 || need >= size - *len) {
        return -1;
    }
    *len += need;
    (*count)++;
    return 0;
}

int loc_parse_scan_text(const char *text, char *macs, int size, int *count)
{
    const char *p = text;
    int len = 0;

    *count = 0;
    macs[0] = '\0';

    while (*p != '\0') {
        char line[256];
        const char *e = strchr(p, '\n');
        size_t n = (e != NULL) ? (size_t)(e - p) : strlen(p);
        char bssid[20];
        char flags[32];
        char ssid[64];
        int freq;
        int sig;

        if (n >= sizeof(line)) {
            n = sizeof(line) - 1;
        }
        memcpy(line, p, n);
        line[n] = '\0';

        if (strncmp(line, "bssid", 5) != 0 &&
            sscanf(line, "%19s %d %d %31s %63[^\n]",
                   bssid, &freq, &sig, flags, ssid) >= 5) {
            append_ap(macs, size, &len, count, bssid, sig, ssid);
        }

        if (e == NULL) {
            break;
        }
        p = e + 1;
    }
    return (*count >= 2) ? 0 : -1;
}

static int scan_wpa(const char *iface, char *macs, int size, int *count)
{
    char cmd[160];
    char text[16384];
    size_t used = 0;
    FILE *fp;

    snprintf(cmd, sizeof(cmd), "wpa_cli -i %.31s scan_results 2>/dev/null", iface);
    fp = popen(cmd, "r");
    if (fp == NULL) {
        return -1;
    }
    while (used < sizeof(text) - 1 && fgets(text + used, (int)(sizeof(text) - used), fp) != NULL) {
        used = strlen(text);
    }
    pclose(fp);
    text[used] = '\0';
    return loc_parse_scan_text(text, macs, size, count);
}

static int scan_iwlist(const char *iface, char *macs, int size, int *count)
{
    char cmd[160];
    char line[256];
    char bssid[20] = { 0 };
    char ssid[64] = { 0 };
    int sig = -99;
    int len = 0;
    FILE *fp;

    snprintf(cmd, sizeof(cmd), "iwlist %.31s scan 2>/dev/null", iface);
    fp = popen(cmd, "r");
    if (fp == NULL) {
        return -1;
    }

    *count = 0;
    macs[0] = '\0';

    while (fgets(line, sizeof(line), fp) != NULL) {
        char *p;
        if ((p = strstr(line, "Address: ")) != NULL) {
            snprintf(bssid, sizeof(bssid), "%19s", p + 9);
            ssid[0] = '\0';
            sig = -99;
        } else if ((p = strstr(line, "Signal level=")) != NULL) {
            sig = atoi(p + 13);
        } else if ((p = strstr(line, "ESSID:")) != NULL) {
            snprintf(ssid, sizeof(ssid), "%63s", p + 6);
            if (bssid[0] != '\0') {
                append_ap(macs, size, &len, count, bssid, sig, ssid);
            }
        }
    }
    pclose(fp);
    return (*count >= 2) ? 0 : -1;
}

static int scan_iw(const char *iface, char *macs, int size, int *count)
{
    char cmd[160];
    char line[256];
    char bssid[20] = { 0 };
    char ssid[64] = { 0 };
    int sig = -99;
    int len = 0;
    FILE *fp;

    snprintf(cmd, sizeof(cmd), "iw dev %.31s scan 2>/dev/null", iface);
    fp = popen(cmd, "r");
    if (fp == NULL) {
        return -1;
    }

    *count = 0;
    macs[0] = '\0';

    while (fgets(line, sizeof(line), fp) != NULL) {
        char *p;
        if (strncmp(line, "BSS ", 4) == 0) {
            snprintf(bssid, sizeof(bssid), "%19s", line + 4);
            ssid[0] = '\0';
            sig = -99;
        } else if ((p = strstr(line, "signal: ")) != NULL) {
            sig = atoi(p + 8);
        } else if ((p = strstr(line, "SSID: ")) != NULL) {
            snprintf(ssid, sizeof(ssid), "%63s", p + 6);
            if (bssid[0] != '\0') {
                append_ap(macs, size, &len, count, bssid, sig, ssid);
            }
        }
    }
    pclose(fp);
    return (*count >= 2) ? 0 : -1;
}

static int scan_wifi(char *macs, int size, int *count)
{
    const char *fake = getenv("LOC_TEST_SCAN");
    if (fake != NULL) {
        return loc_parse_scan_text(fake, macs, size, count);
    }
    if (scan_wpa(s_cfg.wifi_iface, macs, size, count) == 0) {
        return 0;
    }
    if (scan_iwlist(s_cfg.wifi_iface, macs, size, count) == 0) {
        return 0;
    }
    if (scan_iw(s_cfg.wifi_iface, macs, size, count) == 0) {
        return 0;
    }
    return -1;
}

int loc_parse_json(const char *json, loc_info_t *out)
{
    cJSON *root;
    cJSON *code;
    cJSON *data;
    cJSON *err;
    cJSON *loc;
    cJSON *radius;
    char buf[192];
    char *comma;
    double lng;
    double lat;

    if (json == NULL || out == NULL) {
        return -1;
    }
    root = cJSON_Parse(json);
    if (root == NULL) {
        return -1;
    }

    code = cJSON_GetObjectItemCaseSensitive(root, "code");
    data = cJSON_GetObjectItemCaseSensitive(root, "data");
    if (!cJSON_IsObject(data)) {
        cJSON_Delete(root);
        return -1;
    }
    err = cJSON_GetObjectItemCaseSensitive(data, "error");
    if (cJSON_IsNumber(err) && err->valueint != 0) {
        cJSON_Delete(root);
        return -1;
    }
    if (cJSON_IsNumber(code) && code->valueint != 200) {
        cJSON_Delete(root);
        return -1;
    }

    loc = cJSON_GetObjectItemCaseSensitive(data, "location");
    if (!cJSON_IsString(loc) || loc->valuestring == NULL) {
        cJSON_Delete(root);
        return -1;
    }
    snprintf(buf, sizeof(buf), "%s", loc->valuestring);
    comma = strchr(buf, ',');
    if (comma == NULL) {
        cJSON_Delete(root);
        return -1;
    }
    *comma = '\0';
    lng = atof(buf);
    lat = atof(comma + 1);
    if (lng == 0.0 && lat == 0.0) {
        cJSON_Delete(root);
        return -1;
    }

    memset(out, 0, sizeof(*out));
    out->lat = lat;
    out->lon = lng;
    out->valid = 1;
    out->source = 1;
    out->updated_ms = now_ms();

    radius = cJSON_GetObjectItemCaseSensitive(data, "radius");
    out->accuracy = cJSON_IsNumber(radius) ? radius->valueint : 0;

    {
        cJSON *v;
        v = cJSON_GetObjectItemCaseSensitive(data, "province");
        if (cJSON_IsString(v)) snprintf(out->province, sizeof(out->province), "%s", v->valuestring);
        v = cJSON_GetObjectItemCaseSensitive(data, "city");
        if (cJSON_IsString(v)) snprintf(out->city, sizeof(out->city), "%s", v->valuestring);
        v = cJSON_GetObjectItemCaseSensitive(data, "district");
        if (cJSON_IsString(v)) snprintf(out->district, sizeof(out->district), "%s", v->valuestring);
        v = cJSON_GetObjectItemCaseSensitive(data, "road");
        if (cJSON_IsString(v)) snprintf(out->road, sizeof(out->road), "%s", v->valuestring);
        v = cJSON_GetObjectItemCaseSensitive(data, "poi");
        if (cJSON_IsString(v)) snprintf(out->poi, sizeof(out->poi), "%s", v->valuestring);
        if (out->poi[0] == '\0') {
            cJSON *pname = cJSON_GetObjectItemCaseSensitive(data, "pname");
            if (cJSON_IsArray(pname) && cJSON_GetArraySize(pname) > 0) {
                cJSON *p0 = cJSON_GetArrayItem(pname, 0);
                if (cJSON_IsString(p0)) {
                    snprintf(out->poi, sizeof(out->poi), "%s", p0->valuestring);
                }
            }
        }
    }

    {
        const char *prov = out->province;
        const char *city = (strcmp(out->province, out->city) == 0) ? "" : out->city;
        snprintf(out->address, sizeof(out->address), "%s%s%s%s%s",
                 prov, city, out->district, out->road, out->poi);
    }
    cJSON_Delete(root);
    return 0;
}

static void load_cache(void)
{
    FILE *fp;
    char line[512];
    loc_info_t t;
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
    n = sscanf(line, "%lf|%lf|%d|%255[^|]|%lld|%d",
               &t.lat, &t.lon, &t.accuracy, t.address, &updated, &t.source);
    if (n >= 5) {
        t.valid = 1;
        t.updated_ms = updated;
        t.seq = 1;
        pthread_mutex_lock(&s_lock);
        s_info = t;
        pthread_mutex_unlock(&s_lock);
        log_info("[loc] 读取缓存: %.4f,%.4f %s", t.lat, t.lon, t.address);
    }
}

static void save_cache(const loc_info_t *info)
{
    FILE *fp;
    char tmp[320];

    snprintf(tmp, sizeof(tmp), "%s.tmp", s_cfg.cache_path);
    fp = fopen(tmp, "w");
    if (fp == NULL) {
        char dir[256];
        char *slash;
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
    fprintf(fp, "%.6f|%.6f|%d|%s|%lld|%d\n",
            info->lat, info->lon, info->accuracy, info->address,
            info->updated_ms, info->source);
    fclose(fp);
    rename(tmp, s_cfg.cache_path);
}

static void set_fixed(void)
{
    loc_info_t t;

    memset(&t, 0, sizeof(t));
    t.valid = 1;
    t.lat = s_cfg.fixed_lat;
    t.lon = s_cfg.fixed_lon;
    t.accuracy = 0;
    t.source = 2;
    t.updated_ms = now_ms();
    snprintf(t.address, sizeof(t.address), "固定坐标（未接入定位）");
    if (s_cfg.gateway[0] == '\0' || s_cfg.appcode[0] == '\0') {
        snprintf(t.err, sizeof(t.err), "未配置 loc_gateway / loc_appcode");
    }
    pthread_mutex_lock(&s_lock);
    t.seq = s_info.seq + 1;
    s_info = t;
    pthread_mutex_unlock(&s_lock);
}

static void set_error(const char *msg)
{
    pthread_mutex_lock(&s_lock);
    snprintf(s_info.err, sizeof(s_info.err), "%.95s", msg ? msg : "");
    s_info.seq++;
    pthread_mutex_unlock(&s_lock);
}

static void fetch_api(void)
{
    char macs[2048];
    char enc_macs[4096];
    char enc_imei[128];
    char form[4600];
    char resp[4096];
    char err[128];
    loc_info_t t;
    int count = 0;

    if (scan_wifi(macs, sizeof(macs), &count) != 0) {
        set_error("扫描不到 2 个 AP");
        return;
    }

    {
        int i;
        int j = 0;
        for (i = 0; macs[i] != '\0' && j < (int)sizeof(enc_macs) - 4; i++) {
            unsigned char c = (unsigned char)macs[i];
            if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
                enc_macs[j++] = (char)c;
            } else {
                snprintf(enc_macs + j, sizeof(enc_macs) - (size_t)j,
                         "%%%02X", c);
                j += 3;
            }
        }
        enc_macs[j] = '\0';
    }
    {
        int i;
        int j = 0;
        for (i = 0; s_cfg.imei[i] != '\0' && j < (int)sizeof(enc_imei) - 4; i++) {
            unsigned char c = (unsigned char)s_cfg.imei[i];
            if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
                enc_imei[j++] = (char)c;
            } else {
                snprintf(enc_imei + j, sizeof(enc_imei) - (size_t)j,
                         "%%%02X", c);
                j += 3;
            }
        }
        enc_imei[j] = '\0';
    }

    snprintf(form, sizeof(form),
             "accesstype=1&imei=%s&ctime=%ld&macs=%s&coor=GCJ02",
             enc_imei, (long)time(NULL), enc_macs);

    if (http_post_form_simple(s_cfg.gateway, 80, "/location/baidu/iot",
                              s_cfg.appcode, form, resp, sizeof(resp),
                              err, sizeof(err)) != 0) {
        set_error(err);
        return;
    }

    memset(&t, 0, sizeof(t));
    if (loc_parse_json(resp, &t) != 0) {
        set_error("定位返回解析失败");
        return;
    }

    pthread_mutex_lock(&s_lock);
    t.seq = s_info.seq + 1;
    s_info = t;
    pthread_mutex_unlock(&s_lock);

    save_cache(&t);
    log_info("[loc] %s (%.5f,%.5f) ±%dm", t.address, t.lat, t.lon, t.accuracy);
}

static void fetch_bridge(void)
{
    char resp[4096];
    char err[128];
    loc_info_t t;

    if (http_post_form_simple(s_cfg.bridge_host, s_cfg.bridge_port,
                              s_cfg.bridge_path, "X", "",
                              resp, sizeof(resp), err, sizeof(err)) != 0) {
        set_error(err);
        return;
    }

    memset(&t, 0, sizeof(t));
    if (loc_parse_json(resp, &t) != 0) {
        set_error("定位桥无有效坐标（AP 不足或接口错误）");
        return;
    }

    pthread_mutex_lock(&s_lock);
    t.seq = s_info.seq + 1;
    s_info = t;
    pthread_mutex_unlock(&s_lock);

    save_cache(&t);
    log_info("[loc] bridge %s (%.5f,%.5f) ±%dm",
             t.address, t.lat, t.lon, t.accuracy);
}

static void *loc_thread(void *arg)
{
    (void)arg;
    while (s_running) {
        if (s_cfg.use_bridge) {
            fetch_bridge();
        } else {
            fetch_api();
        }
        s_last_refresh_ms = now_ms();

        pthread_mutex_lock(&s_lock);
        if (s_running) {
            struct timespec ts;
            struct timeval tv;
            int sec = s_cfg.min_interval_sec;
            if (sec < 10) sec = 10;
            gettimeofday(&tv, NULL);
            ts.tv_sec = tv.tv_sec + sec;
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

int loc_service_start(const loc_config_t *cfg)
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
    s_cfg.use_api = cfg->use_api;
    s_cfg.use_bridge = cfg->use_bridge;
    s_cfg.fixed_lat = cfg->fixed_lat;
    s_cfg.fixed_lon = cfg->fixed_lon;
    s_cfg.min_interval_sec = cfg->min_interval_sec;
    snprintf(s_cfg.gateway, sizeof(s_cfg.gateway), "%s", cfg->gateway);
    snprintf(s_cfg.appcode, sizeof(s_cfg.appcode), "%s", cfg->appcode);
    snprintf(s_cfg.imei, sizeof(s_cfg.imei), "%s", cfg->imei);
    snprintf(s_cfg.wifi_iface, sizeof(s_cfg.wifi_iface), "%s", cfg->wifi_iface);
    snprintf(s_cfg.bridge_host, sizeof(s_cfg.bridge_host), "%s", cfg->bridge_host);
    s_cfg.bridge_port = cfg->bridge_port;
    snprintf(s_cfg.bridge_path, sizeof(s_cfg.bridge_path), "%s", cfg->bridge_path);
    snprintf(s_cfg.cache_path, sizeof(s_cfg.cache_path), "%s", cfg->cache_path);

    if (!s_cfg.enable) {
        log_info("[loc] 未启用");
        return 0;
    }

    load_cache();

    if (s_cfg.use_bridge) {
        if (s_cfg.bridge_host[0] == '\0') {
            set_fixed();
            log_warn("[loc] 桥接地址为空，使用固定坐标");
            return 0;
        }
    } else if (!s_cfg.use_api || s_cfg.gateway[0] == '\0' ||
               s_cfg.appcode[0] == '\0') {
        set_fixed();
        if (!s_cfg.use_api) {
            log_info("[loc] 固定坐标模式");
        } else {
            log_warn("[loc] 缺少 gateway/appcode，使用固定坐标");
        }
        return 0;
    }

    s_running = 1;
    s_refresh = 0;
    s_last_refresh_ms = 0;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 384 * 1024);
    if (pthread_create(&s_tid, &attr, loc_thread, NULL) != 0) {
        s_running = 0;
        pthread_attr_destroy(&attr);
        set_fixed();
        log_error("[loc] 线程创建失败，使用固定坐标");
        return -1;
    }
    pthread_attr_destroy(&attr);

    if (s_cfg.use_bridge) {
        log_info("[loc] 启动: bridge=%s:%d%s",
                 s_cfg.bridge_host, s_cfg.bridge_port, s_cfg.bridge_path);
    } else {
        log_info("[loc] 启动: gateway=%s iface=%s",
                 s_cfg.gateway, s_cfg.wifi_iface);
    }
    return 0;
}

void loc_service_stop(void)
{
    if (!s_running) {
        return;
    }
    s_running = 0;
    pthread_mutex_lock(&s_lock);
    pthread_cond_broadcast(&s_cond);
    pthread_mutex_unlock(&s_lock);
    pthread_join(s_tid, NULL);
    log_info("[loc] 停止");
}

void loc_service_snapshot(loc_info_t *out)
{
    if (out == NULL) {
        return;
    }
    pthread_mutex_lock(&s_lock);
    *out = s_info;
    pthread_mutex_unlock(&s_lock);
}

int loc_service_refresh(void)
{
    long long now;

    if (!s_running) {
        return -1;
    }
    now = now_ms();
    if (s_last_refresh_ms > 0 &&
        now - s_last_refresh_ms < (long long)s_cfg.min_interval_sec * 1000LL) {
        return -1;
    }
    pthread_mutex_lock(&s_lock);
    s_refresh = 1;
    pthread_cond_signal(&s_cond);
    pthread_mutex_unlock(&s_lock);
    return 0;
}

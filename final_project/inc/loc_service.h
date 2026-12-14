#ifndef __LOC_SERVICE_H__
#define __LOC_SERVICE_H__

/*
 * 定位服务：阿里云市场「聚美智数 智能硬件定位」。
 *
 *   WiFi 扫描（wpa_cli / iwlist / iw）得到 >=2 个 BSSID
 *     -> POST /location/baidu/iot（APPCODE 鉴权）
 *     -> data.location "经度,纬度" + 结构化地址
 *
 * 没有 AppCode / 扫不到 AP 时回退到固定坐标，页面仍可用。
 */

typedef struct {
    int  valid;
    double lat;
    double lon;
    int  accuracy;          /* 米 */
    char province[32];
    char city[32];
    char district[32];
    char road[64];
    char poi[64];
    char address[256];
    int  source;            /* 0 none, 1 api, 2 fixed, 3 cache */
    long long updated_ms;
    unsigned int seq;
    char err[96];
} loc_info_t;

typedef struct {
    int  enable;
    int  use_api;           /* 1 api, 0 fixed */
    int  use_bridge;        /* 1 = 通过 PC 局域网桥取定位 */
    char gateway[128];      /* xxx.market.alicloudapi.com */
    char appcode[128];
    char imei[32];
    char wifi_iface[32];
    char bridge_host[64];
    int  bridge_port;
    char bridge_path[64];
    double fixed_lat;
    double fixed_lon;
    int  min_interval_sec;
    char cache_path[256];
} loc_config_t;

int  loc_service_start(const loc_config_t *cfg);
void loc_service_stop(void);
void loc_service_snapshot(loc_info_t *out);
int  loc_service_refresh(void);

const char *loc_source_name(int source);

/* 单元测试用 */
int loc_parse_json(const char *json, loc_info_t *out);
int loc_parse_scan_text(const char *text, char *macs, int size, int *count);

#endif

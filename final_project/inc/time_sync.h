#ifndef __TIME_SYNC_H__
#define __TIME_SYNC_H__

/*
 * 阿里云云市场“世界标准时间/北京时间校准”接口校时。
 * GET http://timezone.market.alicloudapi.com/timezone?city=北京
 * 返回 JSON 的 beijing 字段，例如 "2026-12-09 16:48:39"。
 */

typedef struct {
    int  enable;
    int  interval_sec;          /* 两次校时间隔，默认 6 小时 */
    char gateway[64];
    char path[128];
    char appcode[64];
} time_sync_config_t;

int  time_sync_start(const time_sync_config_t *cfg);
void time_sync_stop(void);

#endif

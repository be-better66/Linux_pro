#ifndef __VOICE_SERVICE_H__
#define __VOICE_SERVICE_H__

/*
 * 语音命令 → 板载 LED（/dev/led_drv）
 *
 * 输入源（voice_source）：
 *   udp     PC 上的 Windows 语音识别桥发 UDP（默认，最稳）
 *   msc     原语音库：arecord 3s → TCP 54321 → Ubuntu main → XML 命令 ID
 *   serial  串口语音模块，按行输出“开灯/关灯/OPEN/CLOSE”
 *   file    读 /tmp/voice_cmd 最后一行（调试/外部桥）
 *   off     关闭
 *
 * LED 驱动：write(/dev/led_drv, [state, led_num], 2)
 *   state: 1 亮 / 0 灭；led_num: 8~11（D9=9）
 */

typedef struct {
    int enable;
    int source;              /* 0 off, 1 udp, 2 serial, 3 file */
    int udp_port;
    char serial_port[64];
    int serial_baud;
    char file_path[128];
    char led_dev[64];
    int led_num;

    /* MSC 原语音库 */
    char msc_ip[64];
    int  msc_port;
    int  msc_id_on;
    int  msc_id_off;
    char arecord_cmd[256];
    char native_pcm[128];
    char msc_pcm[128];
} voice_config_t;

typedef struct {
    int on;                  /* 1 亮, 0 灭 */
    int valid;               /* 最近一次命令是否成功 */
    unsigned int seq;
    char last_cmd[64];
    char err[96];
} voice_state_t;

enum {
    VOICE_SRC_OFF = 0,
    VOICE_SRC_UDP,
    VOICE_SRC_SERIAL,
    VOICE_SRC_FILE,
    VOICE_SRC_MSC
};

int  voice_service_start(const voice_config_t *cfg);
void voice_service_stop(void);
void voice_service_snapshot(voice_state_t *out);
int  voice_service_toggle(void);       /* 手动切换，返回新状态 */
int  voice_service_set(int on);        /* 手动开/关 */
int  voice_service_trigger(void);      /* MSC：录 3 秒并识别一次，返回 0 表示已开始 */

/* 单元测试用 */
int voice_service_handle_text(const char *text);

#endif

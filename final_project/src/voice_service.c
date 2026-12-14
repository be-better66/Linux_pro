#include "voice_service.h"
#include "log.h"

#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>

static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  s_cond = PTHREAD_COND_INITIALIZER;
static pthread_t       s_tid;
static volatile int    s_running;
static int             s_trigger;
static voice_config_t  s_cfg;
static voice_state_t   s_state;
static int             s_udp_fd = -1;
static int             s_ser_fd = -1;

static void set_error(const char *msg)
{
    pthread_mutex_lock(&s_lock);
    snprintf(s_state.err, sizeof(s_state.err), "%.95s", msg ? msg : "");
    s_state.valid = 0;
    s_state.seq++;
    pthread_mutex_unlock(&s_lock);
}

static int led_apply(int on)
{
    int fd;
    char buf[2];
    char text[8];
    int n;
    int want;
    int ok;

    fd = open(s_cfg.led_dev, O_WRONLY);
    if (fd < 0) {
        char msg[128];
        snprintf(msg, sizeof(msg), "打开 %s 失败: %s",
                 s_cfg.led_dev, strerror(errno));
        set_error(msg);
        return -1;
    }

    if (strncmp(s_cfg.led_dev, "/sys/", 5) == 0) {
        /* sysfs LED：写 "1\n"/"0\n" */
        want = snprintf(text, sizeof(text), "%d\n", on ? 1 : 0);
        n = (int)write(fd, text, (size_t)want);
        ok = (n == want);
    } else {
        /* /dev/led_drv：写 [state, led_num] 两个字节 */
        buf[0] = (char)(on ? 1 : 0);
        buf[1] = (char)s_cfg.led_num;
        n = (int)write(fd, buf, 2);
        ok = (n == 2);
    }
    close(fd);

    pthread_mutex_lock(&s_lock);
    s_state.on = on ? 1 : 0;
    if (ok) {
        s_state.valid = 1;
        s_state.err[0] = '\0';
    } else {
        s_state.valid = 0;
        snprintf(s_state.err, sizeof(s_state.err), "写 LED 失败 (%d)", n);
    }
    s_state.seq++;
    pthread_mutex_unlock(&s_lock);

    if (!ok) {
        log_warn("[voice] 写 %s 失败 (%d)", s_cfg.led_dev, n);
        return -1;
    }
    log_info("[voice] LED %s (%s)", on ? "ON" : "OFF", s_cfg.led_dev);
    return 0;
}

static int contains_ci(const char *hay, const char *needle)
{
    size_t n = strlen(needle);
    const char *p = hay;
    while (*p != '\0') {
        size_t i;
        for (i = 0; i < n && p[i] != '\0'; i++) {
            char a = p[i];
            char b = needle[i];
            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
            if (a != b) {
                break;
            }
        }
        if (i == n) {
            return 1;
        }
        p++;
    }
    return 0;
}

int voice_service_handle_text(const char *text)
{
    char cmd[64];
    int on;

    if (text == NULL) {
        return -1;
    }
    snprintf(cmd, sizeof(cmd), "%s", text);

    if (strstr(cmd, "切换") != NULL || contains_ci(cmd, "toggle")) {
        pthread_mutex_lock(&s_lock);
        on = s_state.on ? 0 : 1;
        pthread_mutex_unlock(&s_lock);
    } else if (strstr(cmd, "开") != NULL || strstr(cmd, "亮") != NULL ||
               contains_ci(cmd, "open") || contains_ci(cmd, "on") ||
               strcmp(cmd, "1") == 0) {
        on = 1;
    } else if (strstr(cmd, "关") != NULL || strstr(cmd, "灭") != NULL ||
               contains_ci(cmd, "close") || contains_ci(cmd, "off") ||
               strcmp(cmd, "0") == 0) {
        on = 0;
    } else {
        return -1;
    }

    pthread_mutex_lock(&s_lock);
    snprintf(s_state.last_cmd, sizeof(s_state.last_cmd), "%.63s", cmd);
    pthread_mutex_unlock(&s_lock);

    return led_apply(on);
}

int voice_service_set(int on)
{
    return led_apply(on ? 1 : 0);
}

int voice_service_toggle(void)
{
    int on;
    pthread_mutex_lock(&s_lock);
    on = s_state.on ? 0 : 1;
    pthread_mutex_unlock(&s_lock);
    led_apply(on);
    return on;
}

void voice_service_snapshot(voice_state_t *out)
{
    if (out == NULL) {
        return;
    }
    pthread_mutex_lock(&s_lock);
    *out = s_state;
    pthread_mutex_unlock(&s_lock);
}

static void udp_loop(void)
{
    struct sockaddr_in addr;
    struct sockaddr_in from;
    socklen_t fromlen;
    char buf[128];

    s_udp_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (s_udp_fd < 0) {
        set_error("UDP socket 创建失败");
        return;
    }

    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((uint16_t)s_cfg.udp_port);
    if (bind(s_udp_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        set_error("UDP 绑定失败");
        close(s_udp_fd);
        s_udp_fd = -1;
        return;
    }

    log_info("[voice] UDP 监听 0.0.0.0:%d", s_cfg.udp_port);

    while (s_running) {
        struct pollfd pfd;
        int pr;
        pfd.fd = s_udp_fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        pr = poll(&pfd, 1, 200);
        if (pr > 0 && (pfd.revents & POLLIN)) {
            int n;
            fromlen = sizeof(from);
            n = (int)recvfrom(s_udp_fd, buf, sizeof(buf) - 1, 0,
                              (struct sockaddr *)&from, &fromlen);
            if (n > 0) {
                buf[n] = '\0';
                if (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) {
                    buf[n - 1] = '\0';
                }
                voice_service_handle_text(buf);
            }
        }
    }
}

static int serial_open_port(void)
{
    int fd;
    struct termios tio;
    speed_t speed;

    fd = open(s_cfg.serial_port, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) {
        return -1;
    }
    if (tcgetattr(fd, &tio) < 0) {
        close(fd);
        return -1;
    }
    cfmakeraw(&tio);
    speed = (s_cfg.serial_baud == 115200) ? B115200 : B9600;
    cfsetispeed(&tio, speed);
    cfsetospeed(&tio, speed);
    tio.c_cflag |= (CLOCAL | CREAD);
    tio.c_cflag &= ~CRTSCTS;
    tio.c_cc[VMIN] = 0;
    tio.c_cc[VTIME] = 0;
    if (tcsetattr(fd, TCSANOW, &tio) < 0) {
        close(fd);
        return -1;
    }
    tcflush(fd, TCIOFLUSH);
    return fd;
}

static void serial_loop(void)
{
    char line[96];
    int line_len = 0;

    s_ser_fd = serial_open_port();
    if (s_ser_fd < 0) {
        set_error("语音串口打开失败");
        return;
    }
    log_info("[voice] 串口 %s @%d", s_cfg.serial_port, s_cfg.serial_baud);

    while (s_running) {
        struct pollfd pfd;
        int pr;
        pfd.fd = s_ser_fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        pr = poll(&pfd, 1, 200);
        if (pr > 0 && (pfd.revents & POLLIN)) {
            char buf[64];
            int n = (int)read(s_ser_fd, buf, sizeof(buf));
            int i;
            if (n < 0) {
                n = 0;
            }
            for (i = 0; i < n; i++) {
                char c = buf[i];
                if (c == '\r') {
                    continue;
                }
                if (c == '\n') {
                    if (line_len > 0) {
                        line[line_len] = '\0';
                        voice_service_handle_text(line);
                        line_len = 0;
                    }
                    continue;
                }
                if (line_len < (int)sizeof(line) - 1) {
                    line[line_len++] = c;
                } else {
                    line_len = 0;
                }
            }
        }
    }
}

static void file_loop(void)
{
    long long last = 0;

    while (s_running) {
        struct stat st;
        if (stat(s_cfg.file_path, &st) == 0) {
            long long m = (long long)st.st_mtime * 1000LL + (long long)st.st_size;
            if (m != last) {
                FILE *fp = fopen(s_cfg.file_path, "r");
                if (fp != NULL) {
                    char line[96];
                    char last_line[96] = { 0 };
                    while (fgets(line, sizeof(line), fp) != NULL) {
                        snprintf(last_line, sizeof(last_line), "%s", line);
                    }
                    fclose(fp);
                    if (last_line[0] != '\0') {
                        char *p = last_line;
                        while (*p == ' ' || *p == '\t') {
                            p++;
                        }
                        {
                            size_t n = strlen(p);
                            while (n > 0 && (p[n - 1] == '\n' || p[n - 1] == '\r')) {
                                p[--n] = '\0';
                            }
                        }
                        if (p[0] != '\0') {
                            voice_service_handle_text(p);
                        }
                    }
                }
                last = m;
            }
        }
        usleep(200000);
    }
}

/*
 * GEC6818 的 ALC5623 采集只支持 48 kHz 立体声。
 * MSC 要 16 kHz 单声道：每 3 帧取左声道 3 个样本平均（盒式低通）。
 */
static int pcm48_to_16(const char *in_path, const char *out_path)
{
    FILE *in;
    FILE *out;
    int16_t frame[2];
    int16_t avg;
    int32_t sum = 0;
    int n = 0;
    int wrote = 0;

    in = fopen(in_path, "rb");
    if (in == NULL) {
        return -1;
    }
    out = fopen(out_path, "wb");
    if (out == NULL) {
        fclose(in);
        return -1;
    }

    while (fread(frame, sizeof(frame), 1, in) == 1) {
        sum += frame[0];
        n++;
        if (n == 3) {
            avg = (int16_t)(sum / 3);
            if (fwrite(&avg, sizeof(avg), 1, out) != 1) {
                fclose(in);
                fclose(out);
                return -1;
            }
            wrote++;
            sum = 0;
            n = 0;
        }
    }

    fclose(in);
    fclose(out);
    return (wrote > 0) ? 0 : -1;
}

static int msc_send_pcm(char *xml, int xml_size)
{
    int fd;
    int sock;
    int n;
    int total = 0;
    char buf[4096];
    struct sockaddr_in addr;
    struct timeval tv;
    FILE *fp;

    fd = open(s_cfg.msc_pcm, O_RDONLY);
    if (fd < 0) {
        set_error("录音文件不存在（检查 arecord）");
        return -1;
    }

    sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        close(fd);
        set_error("TCP socket 创建失败");
        return -1;
    }

    tv.tv_sec = 8;
    tv.tv_usec = 0;
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)s_cfg.msc_port);
    addr.sin_addr.s_addr = inet_addr(s_cfg.msc_ip);
    if (addr.sin_addr.s_addr == INADDR_NONE) {
        struct hostent *he = gethostbyname(s_cfg.msc_ip);
        if (he == NULL || he->h_addrtype != AF_INET) {
            close(sock);
            close(fd);
            set_error("MSC 服务器 IP 无效");
            return -1;
        }
        memcpy(&addr.sin_addr, he->h_addr_list[0], sizeof(addr.sin_addr));
    }

    if (connect(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(sock);
        close(fd);
        set_error("连接 Ubuntu MSC 服务器失败");
        return -1;
    }

    fp = fdopen(fd, "rb");
    if (fp == NULL) {
        close(sock);
        close(fd);
        set_error("打开 PCM 文件失败");
        return -1;
    }
    while ((n = (int)fread(buf, 1, sizeof(buf), fp)) > 0) {
        int off = 0;
        while (off < n) {
            int w = (int)send(sock, buf + off, (size_t)(n - off), 0);
            if (w <= 0) {
                fclose(fp);
                close(sock);
                set_error("发送 PCM 失败");
                return -1;
            }
            off += w;
            total += w;
        }
    }
    fclose(fp);
    shutdown(sock, SHUT_WR);
    log_info("[voice] 发送 PCM %d 字节", total);

    n = 0;
    while (n < xml_size - 1) {
        int r = (int)recv(sock, xml + n, (size_t)(xml_size - 1 - n), 0);
        if (r <= 0) {
            break;
        }
        n += r;
    }
    xml[n] = '\0';
    close(sock);

    if (n <= 0) {
        set_error("MSC 服务器没有返回 XML");
        return -1;
    }
    return 0;
}

static void msc_loop(void)
{
    while (s_running) {
        char xml[4096];
        char *p;
        int id;
        int rc;

        pthread_mutex_lock(&s_lock);
        while (s_running && !s_trigger) {
            pthread_cond_wait(&s_cond, &s_lock);
        }
        s_trigger = 0;
        pthread_mutex_unlock(&s_lock);
        if (!s_running) {
            break;
        }

        log_info("[voice] MSC 录音 3 秒...");
        rc = system(s_cfg.arecord_cmd);
        if (rc != 0) {
            set_error("arecord 失败，检查麦克风和 ALSA");
            continue;
        }

        if (pcm48_to_16(s_cfg.native_pcm, s_cfg.msc_pcm) != 0) {
            set_error("PCM 48k→16k 转换失败");
            continue;
        }

        if (msc_send_pcm(xml, sizeof(xml)) < 0) {
            continue;
        }

        p = strstr(xml, "id=\"");
        if (p == NULL) {
            set_error("XML 里没有命令 ID");
            continue;
        }
        id = atoi(p + 4);

        pthread_mutex_lock(&s_lock);
        snprintf(s_state.last_cmd, sizeof(s_state.last_cmd), "MSC id=%d", id);
        pthread_mutex_unlock(&s_lock);

        if (id == s_cfg.msc_id_on) {
            led_apply(1);
        } else if (id == s_cfg.msc_id_off) {
            led_apply(0);
        } else {
            char msg[96];
            snprintf(msg, sizeof(msg), "未识别为开灯/关灯 (id=%d)", id);
            set_error(msg);
        }
    }
}

int voice_service_trigger(void)
{
    if (!s_running || s_cfg.source != VOICE_SRC_MSC) {
        return -1;
    }
    pthread_mutex_lock(&s_lock);
    s_trigger = 1;
    pthread_cond_signal(&s_cond);
    pthread_mutex_unlock(&s_lock);
    return 0;
}

static void *voice_thread(void *arg)
{
    (void)arg;
    if (s_cfg.source == VOICE_SRC_UDP) {
        udp_loop();
    } else if (s_cfg.source == VOICE_SRC_SERIAL) {
        serial_loop();
    } else if (s_cfg.source == VOICE_SRC_FILE) {
        file_loop();
    } else if (s_cfg.source == VOICE_SRC_MSC) {
        msc_loop();
    }
    return NULL;
}

int voice_service_start(const voice_config_t *cfg)
{
    pthread_attr_t attr;

    if (cfg == NULL) {
        return -1;
    }
    if (s_running) {
        return 0;
    }

    memset(&s_state, 0, sizeof(s_state));
    memset(&s_cfg, 0, sizeof(s_cfg));
    s_cfg.enable = cfg->enable;
    s_cfg.source = cfg->source;
    s_cfg.udp_port = cfg->udp_port;
    s_cfg.serial_baud = cfg->serial_baud;
    s_cfg.led_num = cfg->led_num;
    s_cfg.msc_port = cfg->msc_port;
    s_cfg.msc_id_on = cfg->msc_id_on ? cfg->msc_id_on : 50;
    s_cfg.msc_id_off = cfg->msc_id_off ? cfg->msc_id_off : 51;
    snprintf(s_cfg.serial_port, sizeof(s_cfg.serial_port), "%s", cfg->serial_port);
    snprintf(s_cfg.file_path, sizeof(s_cfg.file_path), "%s", cfg->file_path);
    snprintf(s_cfg.led_dev, sizeof(s_cfg.led_dev), "%s", cfg->led_dev);
    snprintf(s_cfg.msc_ip, sizeof(s_cfg.msc_ip), "%s", cfg->msc_ip);
    snprintf(s_cfg.arecord_cmd, sizeof(s_cfg.arecord_cmd), "%s", cfg->arecord_cmd);
    snprintf(s_cfg.native_pcm, sizeof(s_cfg.native_pcm), "%s", cfg->native_pcm);
    snprintf(s_cfg.msc_pcm, sizeof(s_cfg.msc_pcm), "%s", cfg->msc_pcm);

    if (!s_cfg.enable || s_cfg.source == VOICE_SRC_OFF) {
        log_info("[voice] 未启用");
        return 0;
    }

    s_running = 1;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 256 * 1024);
    if (pthread_create(&s_tid, &attr, voice_thread, NULL) != 0) {
        s_running = 0;
        pthread_attr_destroy(&attr);
        log_error("[voice] 线程创建失败");
        return -1;
    }
    pthread_attr_destroy(&attr);

    log_info("[voice] 启动: source=%d led=%s D%d",
             s_cfg.source, s_cfg.led_dev, s_cfg.led_num);
    return 0;
}

void voice_service_stop(void)
{
    if (!s_running) {
        return;
    }
    s_running = 0;
    pthread_mutex_lock(&s_lock);
    pthread_cond_signal(&s_cond);
    pthread_mutex_unlock(&s_lock);
    pthread_join(s_tid, NULL);
    if (s_udp_fd >= 0) {
        close(s_udp_fd);
        s_udp_fd = -1;
    }
    if (s_ser_fd >= 0) {
        close(s_ser_fd);
        s_ser_fd = -1;
    }
    log_info("[voice] 停止");
}

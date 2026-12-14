#include "rpm_service.h"
#include "log.h"

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include <sys/stat.h>
#include <sys/time.h>

#ifndef B115200
#define B115200 115200
#endif

#define RPM_STALE_MS        2000
#define RPM_SEND_PERIOD_MS  2000
#define RPM_OPEN_RETRY_MS   2000

static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t       s_tid;
static volatile int    s_running;
static int             s_fd = -1;

static rpm_sample_t    s_sample;
static rpm_src_t       s_source = RPM_SRC_SIM;
static double          s_target;
static int             s_force_send;

static char            s_port[64];
static char            s_file[128];
static char            s_line[64];
static int             s_line_len;

static long long now_ms(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (long long)tv.tv_sec * 1000LL + (long long)(tv.tv_usec / 1000);
}

int rpm_service_checksum(const char *body, int len)
{
    int x = 0;
    int i;
    for (i = 0; i < len; i++) {
        x ^= (unsigned char)body[i];
    }
    return x & 0xFF;
}

int rpm_service_parse_frame(const char *line, rpm_sample_t *out)
{
    const char *star;
    const char *p;
    char       *end;
    int         len;
    int         cs;
    double      rpm;
    long        dir;
    long        duty;
    long        flags;

    if (line == NULL || out == NULL || line[0] != '$') {
        return -1;
    }

    star = strchr(line, '*');
    if (star == NULL) {
        return -1;
    }
    len = (int)(star - line - 1);
    if (len <= 0) {
        return -1;
    }

    cs = (int)strtol(star + 1, &end, 16);
    if (end == star + 1) {
        return -1;
    }
    if (cs != rpm_service_checksum(line + 1, len)) {
        return -1;
    }
    if (strncmp(line + 1, "RPM,", 4) != 0) {
        return -1;
    }

    p = line + 5;
    rpm = strtod((char *)p, &end);
    if (end == p || *end != ',') {
        return -1;
    }
    p = end + 1;
    dir = strtol((char *)p, &end, 10);
    if (end == p || *end != ',') {
        return -1;
    }
    p = end + 1;
    duty = strtol((char *)p, &end, 10);
    if (end == p || *end != ',') {
        return -1;
    }
    p = end + 1;
    flags = strtol((char *)p, &end, 10);
    if (end == p) {
        return -1;
    }

    memset(out, 0, sizeof(*out));
    out->source    = RPM_SRC_SERIAL;
    out->valid     = 1;
    out->rpm       = rpm;
    out->duty      = (duty < 0) ? 0 : (duty > 1000 ? 1000 : (int)duty);
    out->motor_on  = (flags & 0x01) ? 1 : 0;
    out->fault     = (flags & 0x02) ? 1 : 0;
    out->open_loop = (flags & 0x08) ? 1 : 0;
    out->ts_ms     = now_ms();
    (void)dir;
    return 0;
}

const char *rpm_source_name(rpm_src_t src)
{
    switch (src) {
    case RPM_SRC_SIM:    return "SIM";
    case RPM_SRC_FILE:   return "FILE";
    case RPM_SRC_SERIAL: return "MCU";
    default:             return "?";
    }
}

static void sample_update(const rpm_sample_t *src)
{
    pthread_mutex_lock(&s_lock);
    s_sample = *src;
    s_sample.target = s_target;
    pthread_mutex_unlock(&s_lock);
}

static void sample_invalid(const char *err)
{
    pthread_mutex_lock(&s_lock);
    s_sample.valid = 0;
    s_sample.source = s_source;
    snprintf(s_sample.err, sizeof(s_sample.err), "%s", err ? err : "");
    s_sample.target = s_target;
    pthread_mutex_unlock(&s_lock);
}

static int serial_open_port(const char *port)
{
    int fd;
    struct termios tio;

    fd = open(port, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) {
        return -1;
    }
    if (tcgetattr(fd, &tio) < 0) {
        close(fd);
        return -1;
    }

    cfmakeraw(&tio);
    cfsetispeed(&tio, B115200);
    cfsetospeed(&tio, B115200);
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

static void serial_send_body(int fd, const char *body)
{
    char frame[96];
    int  n;
    n = snprintf(frame, sizeof(frame), "$%s*%02X\r\n",
                 body, rpm_service_checksum(body, (int)strlen(body)));
    if (n > 0 && n < (int)sizeof(frame)) {
        if (write(fd, frame, (size_t)n) < 0) {
            /* non-blocking write may fail; next period retries */
        }
    }
}

static void serial_send_target(int fd, double target)
{
    char body[48];
    int  x10 = (int)(target * 10.0);
    int  a = (x10 < 0) ? -x10 : x10;

    snprintf(body, sizeof(body), "SPD,%s%d.%d", (x10 < 0) ? "-" : "", a / 10, a % 10);
    serial_send_body(fd, body);
}

static void serial_tick(void)
{
    static long long last_open = 0;
    static long long last_send = 0;
    static long long last_frame = 0;
    static double    sent_target = -1.0;
    long long now = now_ms();
    double target;
    int force;
    struct pollfd pfd;
    int pr;

    if (s_fd < 0) {
        if (now - last_open < RPM_OPEN_RETRY_MS) {
            return;
        }
        last_open = now;
        s_fd = serial_open_port(s_port);
        if (s_fd < 0) {
            sample_invalid("串口打开失败");
            return;
        }
        log_info("[rpm] 串口已打开: %s", s_port);
        last_frame = now;
    }

    pfd.fd = s_fd;
    pfd.events = POLLIN;
    pfd.revents = 0;
    pr = poll(&pfd, 1, 50);
    if (pr > 0 && (pfd.revents & POLLIN)) {
        char buf[128];
        int  n = (int)read(s_fd, buf, sizeof(buf));
        int  i;
        if (n < 0) {
            n = 0;
        }
        for (i = 0; i < n; i++) {
            char c = buf[i];
            if (c == '\r') {
                continue;
            }
            if (c == '\n') {
                if (s_line_len > 0) {
                    rpm_sample_t tmp;
                    s_line[s_line_len] = '\0';
                    if (rpm_service_parse_frame(s_line, &tmp) == 0) {
                        pthread_mutex_lock(&s_lock);
                        s_sample = tmp;
                        s_sample.target = s_target;
                        pthread_mutex_unlock(&s_lock);
                        last_frame = now;
                    }
                    s_line_len = 0;
                }
                continue;
            }
            if (s_line_len < (int)sizeof(s_line) - 1) {
                s_line[s_line_len++] = c;
            } else {
                s_line_len = 0;
            }
        }
    }

    pthread_mutex_lock(&s_lock);
    target = s_target;
    force = s_force_send;
    s_force_send = 0;
    pthread_mutex_unlock(&s_lock);

    if (target <= 0.05) {
        if (sent_target > 0.05) {
            serial_send_body(s_fd, "STOP");
            sent_target = 0.0;
        }
    } else if (force || now - last_send >= RPM_SEND_PERIOD_MS) {
        serial_send_target(s_fd, target);
        sent_target = target;
        last_send = now;
    }

    if (now - last_frame > RPM_STALE_MS) {
        sample_invalid("串口无数据");
    }
}

static void file_tick(void)
{
    static long long last_read = 0;
    long long now = now_ms();
    FILE *fp;
    char  line[64];
    double v;
    struct stat st;
    rpm_sample_t tmp;

    if (now - last_read < 200) {
        return;
    }
    last_read = now;

    fp = fopen(s_file, "r");
    if (fp == NULL) {
        sample_invalid("文件不存在");
        return;
    }
    if (fgets(line, sizeof(line), fp) == NULL) {
        fclose(fp);
        sample_invalid("文件为空");
        return;
    }
    fclose(fp);

    v = strtod(line, NULL);

    memset(&tmp, 0, sizeof(tmp));
    tmp.source = RPM_SRC_FILE;
    tmp.rpm = v;
    tmp.valid = 1;
    tmp.ts_ms = now;

    if (stat(s_file, &st) == 0) {
        time_t age = time(NULL) - st.st_mtime;
        if (age > 2) {
            tmp.valid = 0;
            snprintf(tmp.err, sizeof(tmp.err), "文件超过 2 s 未更新");
        }
    }
    sample_update(&tmp);
}

static void sim_tick(void)
{
    static long long last = 0;
    long long now = now_ms();
    double t;
    rpm_sample_t tmp;

    if (now - last < 50) {
        return;
    }
    last = now;
    t = (double)now / 1000.0;

    memset(&tmp, 0, sizeof(tmp));
    tmp.source = RPM_SRC_SIM;
    tmp.valid = 1;
    tmp.motor_on = 1;
    tmp.rpm = 120.0 + 80.0 * sin(t * 0.8);
    tmp.ts_ms = now;
    sample_update(&tmp);
}

static void *rpm_thread(void *arg)
{
    (void)arg;
    while (s_running) {
        if (s_source == RPM_SRC_SERIAL) {
            serial_tick();
        } else if (s_source == RPM_SRC_FILE) {
            file_tick();
        } else {
            sim_tick();
        }
        usleep(20000);
    }
    return NULL;
}

int rpm_service_start(const rpm_config_t *cfg)
{
    pthread_attr_t attr;

    if (cfg == NULL) {
        return -1;
    }
    if (s_running) {
        return 0;
    }

    s_source = cfg->source;
    s_target = cfg->target_rpm;
    s_force_send = 0;
    s_line_len = 0;
    s_fd = -1;

    snprintf(s_port, sizeof(s_port), "%s",
             cfg->serial_port ? cfg->serial_port : "/dev/ttySAC2");
    snprintf(s_file, sizeof(s_file), "%s",
             cfg->file_path ? cfg->file_path : "/tmp/motor_rpm");

    memset(&s_sample, 0, sizeof(s_sample));
    s_sample.source = s_source;
    s_sample.target = s_target;
    s_sample.valid = 0;

    s_running = 1;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 256 * 1024);
    if (pthread_create(&s_tid, &attr, rpm_thread, NULL) != 0) {
        s_running = 0;
        pthread_attr_destroy(&attr);
        log_error("[rpm] 线程创建失败");
        return -1;
    }
    pthread_attr_destroy(&attr);

    log_info("[rpm] 服务启动: source=%s port=%s file=%s target=%.1f",
             rpm_source_name(s_source), s_port, s_file, s_target);
    return 0;
}

void rpm_service_stop(void)
{
    if (!s_running) {
        return;
    }
    s_running = 0;
    pthread_join(s_tid, NULL);

    if (s_fd >= 0) {
        serial_send_body(s_fd, "STOP");
        close(s_fd);
        s_fd = -1;
    }

    pthread_mutex_lock(&s_lock);
    s_sample.valid = 0;
    pthread_mutex_unlock(&s_lock);
    log_info("[rpm] 服务停止");
}

void rpm_service_snapshot(rpm_sample_t *out)
{
    if (out == NULL) {
        return;
    }
    pthread_mutex_lock(&s_lock);
    *out = s_sample;
    pthread_mutex_unlock(&s_lock);
}

int rpm_service_set_target(double target_rpm)
{
    if (target_rpm < 0.0) {
        target_rpm = 0.0;
    }
    if (target_rpm > 450.0) {
        target_rpm = 450.0;
    }
    pthread_mutex_lock(&s_lock);
    s_target = target_rpm;
    s_force_send = 1;
    pthread_mutex_unlock(&s_lock);
    return 0;
}

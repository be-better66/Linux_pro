#ifndef __RPM_SERVICE_H__
#define __RPM_SERVICE_H__

#include <stdint.h>

/*
 * RPM service for the GEC6818.
 *
 * Sources:
 *   SERIAL : /dev/ttySAC2, frames from the STM32F407 (default)
 *   FILE   : one number per line in /tmp/motor_rpm (no MCU needed)
 *   SIM    : sine wave, for UI work / fallback demo
 *
 * The service owns one thread and one mutex; the UI only calls
 * rpm_service_snapshot() and never touches the serial port.
 */

typedef enum {
    RPM_SRC_SIM = 0,
    RPM_SRC_FILE,
    RPM_SRC_SERIAL
} rpm_src_t;

typedef struct {
    rpm_src_t source;
    int       valid;       /* 1 = data fresh */
    int       motor_on;    /* flags bit0 */
    int       open_loop;   /* flags bit3 */
    int       fault;       /* flags bit1 */
    double    rpm;         /* signed output-shaft rpm */
    double    target;      /* last target sent to the MCU */
    int       duty;        /* 0..1000 */
    long long ts_ms;       /* CLOCK_REALTIME ms of last valid frame */
    char      err[96];     /* last error, "" if none */
} rpm_sample_t;

typedef struct {
    rpm_src_t   source;
    const char *serial_port;   /* e.g. "/dev/ttySAC2" */
    const char *file_path;     /* e.g. "/tmp/motor_rpm" */
    double      target_rpm;    /* 0 = do not spin */
} rpm_config_t;

int  rpm_service_start(const rpm_config_t *cfg);
void rpm_service_stop(void);

void rpm_service_snapshot(rpm_sample_t *out);
int  rpm_service_set_target(double target_rpm);

const char *rpm_source_name(rpm_src_t src);

/* Exposed for host-side unit tests. */
int rpm_service_checksum(const char *body, int len);
int rpm_service_parse_frame(const char *line, rpm_sample_t *out);

#endif

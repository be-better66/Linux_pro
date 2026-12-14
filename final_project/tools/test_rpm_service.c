#include "rpm_service.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void expect(const char *line, double rpm, int motor_on, int fault, int duty)
{
    rpm_sample_t s;
    int r = rpm_service_parse_frame(line, &s);
    if (r != 0) {
        printf("FAIL parse: %s\n", line);
        assert(0);
    }
    if (fabs(s.rpm - rpm) > 0.01) {
        printf("FAIL rpm: %s -> %.2f (want %.2f)\n", line, s.rpm, rpm);
        assert(0);
    }
    if (s.motor_on != motor_on || s.fault != fault || s.duty != duty) {
        printf("FAIL fields: %s -> motor=%d fault=%d duty=%d\n",
               line, s.motor_on, s.fault, s.duty);
        assert(0);
    }
    printf("ok  %-28s rpm=%7.2f motor=%d fault=%d duty=%4d\n",
           line, s.rpm, s.motor_on, s.fault, s.duty);
}

int main(void)
{
    rpm_sample_t s;

    expect("$RPM,152.3,1,620,3*52", 152.3, 1, 1, 620);
    expect("$RPM,-12.5,-1,80,0*5E", -12.5, 0, 0, 80);
    expect("$RPM,0.0,0,0,0*51", 0.0, 0, 0, 0);
    expect("$RPM,300.0,1,900,11*6A", 300.0, 1, 1, 900);

    assert(rpm_service_checksum("STOP", 4) == 0x18);
    assert(rpm_service_checksum("SPD,150.0", 9) == 0x41);

    /* corrupted checksum must be rejected */
    assert(rpm_service_parse_frame("$RPM,152.3,1,620,3*00", &s) != 0);
    /* garbage must be rejected */
    assert(rpm_service_parse_frame("hello", &s) != 0);
    assert(rpm_service_parse_frame("$RPM,1.0,1,0,0", &s) != 0);

    printf("all rpm_service parser tests passed\n");
    return 0;
}

#include "car.h"

#include <stdio.h>
#include <string.h>

int main(void)
{
    car_config_t c;

    if (car_config_load("res/car/car.cfg", &c) != 0) {
        printf("load failed\n");
        return 1;
    }

    printf("demo=%d rpm_source=%d serial=%s target=%.1f wheel=%d\n",
           c.demo, c.rpm_source, c.rpm_serial, c.rpm_target, c.wheel_mm);
    printf("weather_enable=%d city=%s refresh=%d cache=%s key_len=%d\n",
           c.weather_enable, c.weather_city, c.weather_refresh_min,
           c.weather_cache, (int)strlen(c.weather_key));
    printf("appcode_len=%d gateway=%s\n",
           (int)strlen(c.loc_appcode), c.loc_gateway);

    if (c.demo != 0 || c.rpm_source != RPM_SRC_SERIAL) {
        return 2;
    }
    if (c.weather_enable != 1 || strcmp(c.weather_city, "hangzhou") != 0) {
        return 3;
    }
    if (c.weather_key[0] == 0) {
        printf("warning: res/car/api.cfg has no weather_key\n");
    }
    return 0;
}

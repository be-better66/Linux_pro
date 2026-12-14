#include "car.h"
#include "log.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static void trim(char *s)
{
    char *p = s;
    size_t len;

    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
        p++;
    if (p != s)
        memmove(s, p, strlen(p) + 1);

    len = strlen(s);
    while (len > 0) {
        char c = s[len - 1];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
            s[--len] = 0;
        else
            break;
    }
}

static void copy_str(char *dst, size_t size, const char *src)
{
    if (size == 0)
        return;
    snprintf(dst, size, "%s", src ? src : "");
}

static void add_song(car_config_t *cfg, const char *value_in)
{
    char buf[1024];
    char *title, *artist, *path, *len;
    int idx;

    if (cfg->song_count >= CAR_MAX_SONGS || value_in == NULL)
        return;

    /* 默认歌曲是字符串常量，不能直接改写，先复制到可写缓冲区 */
    snprintf(buf, sizeof(buf), "%s", value_in);

    title = buf;
    artist = strchr(title, '|');
    if (artist == NULL)
        return;
    *artist++ = 0;

    path = strchr(artist, '|');
    if (path == NULL)
        return;
    *path++ = 0;

    len = strchr(path, '|');
    if (len != NULL)
        *len++ = 0;

    trim(title);
    trim(artist);
    trim(path);

    idx = cfg->song_count;
    copy_str(cfg->song_title[idx], CAR_NAME_LEN, title);
    copy_str(cfg->song_artist[idx], CAR_NAME_LEN, artist);
    copy_str(cfg->music[idx], CAR_PATH_LEN, path);
    cfg->song_length[idx] = (len != NULL) ? atoi(len) : 240;
    if (cfg->song_length[idx] <= 0)
        cfg->song_length[idx] = 240;
    cfg->song_count++;
}

static void add_default_songs(car_config_t *cfg)
{
    add_song(cfg, "夜空中最亮的星|逃跑计划|res/music/1.mp3|3");
    add_song(cfg, "平凡之路|朴树|res/music/2.mp3|3");
    add_song(cfg, "海阔天空|Beyond|res/music/3.mp3|3");
}

void car_config_defaults(car_config_t *cfg)
{
    if (cfg == NULL)
        return;
    memset(cfg, 0, sizeof(*cfg));

    cfg->night = 0;
    cfg->volume = 12;
    cfg->temperature = 24;
    cfg->demo = 0;
    cfg->audio = 1;
    cfg->page_anim = 0;

    cfg->rpm_source = RPM_SRC_SERIAL;
    copy_str(cfg->rpm_serial, CAR_PATH_LEN, "/dev/ttySAC2");
    copy_str(cfg->rpm_file, CAR_PATH_LEN, "/tmp/motor_rpm");
    cfg->rpm_target = 150.0;
    cfg->wheel_mm = 65;

    cfg->weather_enable = 1;
    copy_str(cfg->weather_city, sizeof(cfg->weather_city), "hangzhou");
    cfg->weather_refresh_min = 30;
    copy_str(cfg->weather_cache, CAR_PATH_LEN, "res/cache/weather.txt");
    cfg->weather_key[0] = 0;
    cfg->loc_appcode[0] = 0;
    cfg->loc_gateway[0] = 0;

    cfg->loc_enable = 1;
    cfg->loc_use_api = 1;
    cfg->loc_use_bridge = 0;
    copy_str(cfg->loc_imei, sizeof(cfg->loc_imei), "868124081390014");
    copy_str(cfg->loc_wifi_iface, sizeof(cfg->loc_wifi_iface), "wlan0");
    copy_str(cfg->loc_bridge_host, sizeof(cfg->loc_bridge_host), "192.168.137.1");
    cfg->loc_bridge_port = 8090;
    copy_str(cfg->loc_bridge_path, sizeof(cfg->loc_bridge_path), "/loc");
    cfg->loc_fixed_lat = 30.2741;
    cfg->loc_fixed_lon = 120.1551;
    cfg->loc_min_interval = 60;
    copy_str(cfg->loc_cache, CAR_PATH_LEN, "res/cache/loc.txt");

    cfg->time_enable = 1;
    cfg->time_interval_sec = 21600;
    copy_str(cfg->time_gateway, sizeof(cfg->time_gateway),
             "timezone.market.alicloudapi.com");
    copy_str(cfg->time_path, sizeof(cfg->time_path),
             "/timezone?city=%E5%8C%97%E4%BA%AC");
    cfg->time_appcode[0] = 0;

    cfg->voice_enable = 1;
    cfg->voice_source = VOICE_SRC_UDP;
    cfg->voice_udp_port = 9000;
    cfg->voice_serial_baud = 9600;
    copy_str(cfg->voice_serial, sizeof(cfg->voice_serial), "/dev/ttySAC1");
    copy_str(cfg->voice_file, sizeof(cfg->voice_file), "/tmp/voice_cmd");
    copy_str(cfg->voice_led_dev, sizeof(cfg->voice_led_dev), "/sys/class/leds/led2/brightness");
    cfg->voice_led_num = 9;
    copy_str(cfg->voice_msc_ip, sizeof(cfg->voice_msc_ip), "192.168.1.100");
    cfg->voice_msc_port = 54321;
    cfg->voice_msc_id_on = 50;
    cfg->voice_msc_id_off = 51;
    copy_str(cfg->voice_arecord_cmd, sizeof(cfg->voice_arecord_cmd),
             "rm -f /tmp/voice_native-*.pcm /tmp/voice_native.pcm; "
             "timeout -t 5 arecord -D hw:0,0 -d3 -c2 -r48000 -traw "
             "-fS16_LE /tmp/voice_native.pcm || true; "
             "cat /tmp/voice_native-*.pcm > /tmp/voice_native.pcm "
             "2>/dev/null || true");
    copy_str(cfg->voice_native_pcm, sizeof(cfg->voice_native_pcm),
             "/tmp/voice_native.pcm");
    copy_str(cfg->voice_msc_pcm, sizeof(cfg->voice_msc_pcm), "/tmp/voice_mono.raw");

    copy_str(cfg->font, CAR_PATH_LEN, "res/font/simfang.ttf");
    copy_str(cfg->logo, CAR_PATH_LEN, "res/car/logo.bmp");
    copy_str(cfg->bg_day, CAR_PATH_LEN, "res/car/bg_day.bmp");
    copy_str(cfg->bg_night, CAR_PATH_LEN, "res/car/bg_night.bmp");
    copy_str(cfg->icon_nav, CAR_PATH_LEN, "res/car/icon_nav.bmp");
    copy_str(cfg->icon_dash, CAR_PATH_LEN, "res/car/icon_dash.bmp");
    copy_str(cfg->icon_music, CAR_PATH_LEN, "res/car/icon_music.bmp");
    copy_str(cfg->icon_phone, CAR_PATH_LEN, "res/car/icon_phone.bmp");
    copy_str(cfg->icon_setting, CAR_PATH_LEN, "res/car/icon_setting.bmp");
    copy_str(cfg->icon_pic, CAR_PATH_LEN, "res/car/icon_pic.bmp");
    copy_str(cfg->icon_sun, CAR_PATH_LEN, "res/car/icon_sun.bmp");
    copy_str(cfg->icon_moon, CAR_PATH_LEN, "res/car/icon_moon.bmp");
    copy_str(cfg->dash_bg, CAR_PATH_LEN, "res/car/dash_bg.bmp");
    copy_str(cfg->album, CAR_PATH_LEN, "res/car/album.bmp");
    copy_str(cfg->photo_dir, CAR_PATH_LEN, "res/photo");
    copy_str(cfg->reverse, CAR_PATH_LEN, "res/car/reverse.bmp");

    cfg->song_count = 0;
    add_default_songs(cfg);
}

static void load_api_cfg(car_config_t *cfg)
{
    FILE *fp;
    char line[512];

    fp = fopen("res/car/api.cfg", "r");
    if (fp == NULL) {
        return;
    }

    while (fgets(line, sizeof(line), fp) != NULL) {
        char *eq;
        char *key;
        char *value;

        trim(line);
        if (line[0] == 0 || line[0] == '#' || line[0] == ';') {
            continue;
        }
        eq = strchr(line, '=');
        if (eq == NULL) {
            continue;
        }
        *eq = 0;
        key = line;
        value = eq + 1;
        trim(key);
        trim(value);

        if (strcasecmp(key, "weather_key") == 0) {
            copy_str(cfg->weather_key, sizeof(cfg->weather_key), value);
        } else if (strcasecmp(key, "loc_appcode") == 0) {
            copy_str(cfg->loc_appcode, sizeof(cfg->loc_appcode), value);
        } else if (strcasecmp(key, "loc_gateway") == 0) {
            copy_str(cfg->loc_gateway, sizeof(cfg->loc_gateway), value);
        } else if (strcasecmp(key, "time_appcode") == 0) {
            copy_str(cfg->time_appcode, sizeof(cfg->time_appcode), value);
        } else if (strcasecmp(key, "time_gateway") == 0) {
            copy_str(cfg->time_gateway, sizeof(cfg->time_gateway), value);
        }
    }
    fclose(fp);
}

int car_config_load(const char *path, car_config_t *cfg)
{
    FILE *fp;
    char line[1024];

    if (path == NULL || cfg == NULL)
        return -1;

    car_config_defaults(cfg);

    fp = fopen(path, "r");
    if (fp == NULL) {
        log_error("[cfg] %s: %s", path, strerror(errno));
        return -1;
    }

    /* 配置文件里的 song= 会追加到默认歌曲后，先清空 */
    cfg->song_count = 0;

    while (fgets(line, sizeof(line), fp) != NULL) {
        char *eq, *key, *value;

        trim(line);
        if (line[0] == 0 || line[0] == '#' || line[0] == ';')
            continue;

        eq = strchr(line, '=');
        if (eq == NULL)
            continue;
        *eq = 0;
        key = line;
        value = eq + 1;
        trim(key);
        trim(value);

        if (strcasecmp(key, "night") == 0) {
            cfg->night = atoi(value) ? 1 : 0;
        } else if (strcasecmp(key, "volume") == 0) {
            cfg->volume = atoi(value);
            if (cfg->volume < 0) cfg->volume = 0;
            if (cfg->volume > 30) cfg->volume = 30;
        } else if (strcasecmp(key, "temperature") == 0) {
            cfg->temperature = atoi(value);
            if (cfg->temperature < 16) cfg->temperature = 16;
            if (cfg->temperature > 30) cfg->temperature = 30;
        } else if (strcasecmp(key, "demo") == 0) {
            cfg->demo = atoi(value) ? 1 : 0;
        } else if (strcasecmp(key, "audio") == 0) {
            cfg->audio = atoi(value) ? 1 : 0;
        } else if (strcasecmp(key, "page_anim") == 0) {
            cfg->page_anim = atoi(value) ? 1 : 0;
        } else if (strcasecmp(key, "rpm_source") == 0) {
            if (strcasecmp(value, "sim") == 0)
                cfg->rpm_source = RPM_SRC_SIM;
            else if (strcasecmp(value, "file") == 0)
                cfg->rpm_source = RPM_SRC_FILE;
            else
                cfg->rpm_source = RPM_SRC_SERIAL;
        } else if (strcasecmp(key, "rpm_serial") == 0) {
            copy_str(cfg->rpm_serial, CAR_PATH_LEN, value);
        } else if (strcasecmp(key, "rpm_file") == 0) {
            copy_str(cfg->rpm_file, CAR_PATH_LEN, value);
        } else if (strcasecmp(key, "rpm_target") == 0) {
            cfg->rpm_target = atof(value);
            if (cfg->rpm_target < 0.0) cfg->rpm_target = 0.0;
            if (cfg->rpm_target > 450.0) cfg->rpm_target = 450.0;
        } else if (strcasecmp(key, "wheel_mm") == 0) {
            cfg->wheel_mm = atoi(value);
            if (cfg->wheel_mm < 20) cfg->wheel_mm = 20;
            if (cfg->wheel_mm > 300) cfg->wheel_mm = 300;
        } else if (strcasecmp(key, "weather_enable") == 0) {
            cfg->weather_enable = atoi(value) ? 1 : 0;
        } else if (strcasecmp(key, "weather_city") == 0) {
            copy_str(cfg->weather_city, sizeof(cfg->weather_city), value);
        } else if (strcasecmp(key, "weather_refresh_min") == 0) {
            cfg->weather_refresh_min = atoi(value);
            if (cfg->weather_refresh_min < 5) cfg->weather_refresh_min = 5;
            if (cfg->weather_refresh_min > 240) cfg->weather_refresh_min = 240;
        } else if (strcasecmp(key, "weather_cache") == 0) {
            copy_str(cfg->weather_cache, CAR_PATH_LEN, value);
        } else if (strcasecmp(key, "loc_enable") == 0) {
            cfg->loc_enable = atoi(value) ? 1 : 0;
        } else if (strcasecmp(key, "loc_source") == 0) {
            if (strcasecmp(value, "fixed") == 0) {
                cfg->loc_use_api = 0;
                cfg->loc_use_bridge = 0;
            } else if (strcasecmp(value, "bridge") == 0) {
                cfg->loc_use_api = 0;
                cfg->loc_use_bridge = 1;
            } else {
                cfg->loc_use_api = 1;
                cfg->loc_use_bridge = 0;
            }
        } else if (strcasecmp(key, "loc_bridge_host") == 0) {
            copy_str(cfg->loc_bridge_host, sizeof(cfg->loc_bridge_host), value);
        } else if (strcasecmp(key, "loc_bridge_port") == 0) {
            cfg->loc_bridge_port = atoi(value);
            if (cfg->loc_bridge_port <= 0) cfg->loc_bridge_port = 8090;
        } else if (strcasecmp(key, "loc_bridge_path") == 0) {
            copy_str(cfg->loc_bridge_path, sizeof(cfg->loc_bridge_path), value);
        } else if (strcasecmp(key, "loc_imei") == 0) {
            copy_str(cfg->loc_imei, sizeof(cfg->loc_imei), value);
        } else if (strcasecmp(key, "loc_wifi_iface") == 0) {
            copy_str(cfg->loc_wifi_iface, sizeof(cfg->loc_wifi_iface), value);
        } else if (strcasecmp(key, "loc_fixed_lat") == 0) {
            cfg->loc_fixed_lat = atof(value);
        } else if (strcasecmp(key, "loc_fixed_lon") == 0) {
            cfg->loc_fixed_lon = atof(value);
        } else if (strcasecmp(key, "time_enable") == 0) {
            cfg->time_enable = atoi(value);
        } else if (strcasecmp(key, "time_interval") == 0) {
            cfg->time_interval_sec = atoi(value);
        } else if (strcasecmp(key, "time_gateway") == 0) {
            copy_str(cfg->time_gateway, sizeof(cfg->time_gateway), value);
        } else if (strcasecmp(key, "time_path") == 0) {
            copy_str(cfg->time_path, sizeof(cfg->time_path), value);
        } else if (strcasecmp(key, "loc_min_interval") == 0) {
            cfg->loc_min_interval = atoi(value);
            if (cfg->loc_min_interval < 10) cfg->loc_min_interval = 10;
            if (cfg->loc_min_interval > 3600) cfg->loc_min_interval = 3600;
        } else if (strcasecmp(key, "loc_cache") == 0) {
            copy_str(cfg->loc_cache, CAR_PATH_LEN, value);
        } else if (strcasecmp(key, "voice_enable") == 0) {
            cfg->voice_enable = atoi(value) ? 1 : 0;
        } else if (strcasecmp(key, "voice_source") == 0) {
            if (strcasecmp(value, "udp") == 0) cfg->voice_source = VOICE_SRC_UDP;
            else if (strcasecmp(value, "serial") == 0) cfg->voice_source = VOICE_SRC_SERIAL;
            else if (strcasecmp(value, "file") == 0) cfg->voice_source = VOICE_SRC_FILE;
            else if (strcasecmp(value, "msc") == 0) cfg->voice_source = VOICE_SRC_MSC;
            else cfg->voice_source = VOICE_SRC_OFF;
        } else if (strcasecmp(key, "voice_udp_port") == 0) {
            cfg->voice_udp_port = atoi(value);
            if (cfg->voice_udp_port < 1024) cfg->voice_udp_port = 1024;
            if (cfg->voice_udp_port > 65535) cfg->voice_udp_port = 65535;
        } else if (strcasecmp(key, "voice_serial") == 0) {
            copy_str(cfg->voice_serial, sizeof(cfg->voice_serial), value);
        } else if (strcasecmp(key, "voice_serial_baud") == 0) {
            cfg->voice_serial_baud = atoi(value);
            if (cfg->voice_serial_baud <= 0) cfg->voice_serial_baud = 9600;
        } else if (strcasecmp(key, "voice_file") == 0) {
            copy_str(cfg->voice_file, sizeof(cfg->voice_file), value);
        } else if (strcasecmp(key, "voice_led_dev") == 0) {
            copy_str(cfg->voice_led_dev, sizeof(cfg->voice_led_dev), value);
        } else if (strcasecmp(key, "voice_led_num") == 0) {
            cfg->voice_led_num = atoi(value);
            if (cfg->voice_led_num < 8) cfg->voice_led_num = 8;
            if (cfg->voice_led_num > 11) cfg->voice_led_num = 11;
        } else if (strcasecmp(key, "voice_msc_ip") == 0) {
            copy_str(cfg->voice_msc_ip, sizeof(cfg->voice_msc_ip), value);
        } else if (strcasecmp(key, "voice_msc_port") == 0) {
            cfg->voice_msc_port = atoi(value);
            if (cfg->voice_msc_port <= 0) cfg->voice_msc_port = 54321;
        } else if (strcasecmp(key, "voice_msc_id_on") == 0) {
            cfg->voice_msc_id_on = atoi(value);
        } else if (strcasecmp(key, "voice_msc_id_off") == 0) {
            cfg->voice_msc_id_off = atoi(value);
        } else if (strcasecmp(key, "voice_arecord_cmd") == 0) {
            copy_str(cfg->voice_arecord_cmd, sizeof(cfg->voice_arecord_cmd), value);
        } else if (strcasecmp(key, "voice_native_pcm") == 0) {
            copy_str(cfg->voice_native_pcm, sizeof(cfg->voice_native_pcm), value);
        } else if (strcasecmp(key, "voice_msc_pcm") == 0) {
            copy_str(cfg->voice_msc_pcm, sizeof(cfg->voice_msc_pcm), value);
        } else if (strcasecmp(key, "font") == 0) {
            copy_str(cfg->font, CAR_PATH_LEN, value);
        } else if (strcasecmp(key, "logo") == 0) {
            copy_str(cfg->logo, CAR_PATH_LEN, value);
        } else if (strcasecmp(key, "bg_day") == 0) {
            copy_str(cfg->bg_day, CAR_PATH_LEN, value);
        } else if (strcasecmp(key, "bg_night") == 0) {
            copy_str(cfg->bg_night, CAR_PATH_LEN, value);
        } else if (strcasecmp(key, "icon_nav") == 0) {
            copy_str(cfg->icon_nav, CAR_PATH_LEN, value);
        } else if (strcasecmp(key, "icon_dash") == 0) {
            copy_str(cfg->icon_dash, CAR_PATH_LEN, value);
        } else if (strcasecmp(key, "icon_music") == 0) {
            copy_str(cfg->icon_music, CAR_PATH_LEN, value);
        } else if (strcasecmp(key, "icon_phone") == 0) {
            copy_str(cfg->icon_phone, CAR_PATH_LEN, value);
        } else if (strcasecmp(key, "icon_setting") == 0) {
            copy_str(cfg->icon_setting, CAR_PATH_LEN, value);
        } else if (strcasecmp(key, "icon_pic") == 0) {
            copy_str(cfg->icon_pic, CAR_PATH_LEN, value);
        } else if (strcasecmp(key, "icon_sun") == 0) {
            copy_str(cfg->icon_sun, CAR_PATH_LEN, value);
        } else if (strcasecmp(key, "icon_moon") == 0) {
            copy_str(cfg->icon_moon, CAR_PATH_LEN, value);
        } else if (strcasecmp(key, "dash_bg") == 0) {
            copy_str(cfg->dash_bg, CAR_PATH_LEN, value);
        } else if (strcasecmp(key, "album") == 0) {
            copy_str(cfg->album, CAR_PATH_LEN, value);
        } else if (strcasecmp(key, "photo_dir") == 0) {
            copy_str(cfg->photo_dir, CAR_PATH_LEN, value);
        } else if (strcasecmp(key, "reverse") == 0) {
            copy_str(cfg->reverse, CAR_PATH_LEN, value);
        } else if (strcasecmp(key, "song") == 0) {
            add_song(cfg, value);
        }
    }

    fclose(fp);

    if (cfg->song_count == 0) {
        log_warn("[car] no song in config, use default songs");
        add_default_songs(cfg);
    }

    load_api_cfg(cfg);
    return 0;
}

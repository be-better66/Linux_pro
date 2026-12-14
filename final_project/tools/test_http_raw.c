#include "http.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    char resp[4096];
    char err[128];
    const char *gateway = argv[1];
    const char *appcode = argv[2];
    const char *form =
        "accesstype=0&imei=868124081390014&ctime=1796697000"
        "&bts=460,0,14242,31504444,99&coor=GCJ02";
    int rc = http_post_form_simple(gateway, 80, "/location/baidu/iot",
                                   appcode, form, resp, sizeof(resp),
                                   err, sizeof(err));
    printf("rc=%d err=%s\nbody=[%s]\n", rc, err, resp);
    return rc;
}

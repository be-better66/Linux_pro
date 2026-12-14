#include "http.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#define HTTP_RAW_MAX 65536

static void set_err(char *err, size_t err_size, const char *msg)
{
    if (err != NULL && err_size > 0) {
        snprintf(err, err_size, "%.*s", (int)(err_size - 1),
                 msg != NULL ? msg : "");
    }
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

static int send_all(int fd, const char *buf, size_t len)
{
    size_t off = 0;
    while (off < len) {
        ssize_t n = send(fd, buf + off, len - off, 0);
        if (n <= 0) {
            return -1;
        }
        off += (size_t)n;
    }
    return 0;
}

/*
 * 把 chunked 正文解码到 out；返回解码长度，失败返回 -1。
 * 阿里云网关有时返回 Content-Length，有时 chunked，这里都兼容。
 */
static int decode_chunked(const char *body, size_t body_len,
                          char *out, size_t out_size)
{
    size_t in = 0;
    size_t out_len = 0;

    while (in < body_len) {
        char *end = NULL;
        unsigned long chunk;
        size_t line_len;
        const char *p = body + in;

        chunk = strtoul(p, &end, 16);
        if (end == p) {
            return -1;
        }
        line_len = (size_t)(end - p);
        in += line_len;
        if (in + 2 <= body_len && body[in] == '\r' && body[in + 1] == '\n') {
            in += 2;
        }
        if (chunk == 0) {
            break;
        }
        if (in + chunk > body_len) {
            return -1;
        }
        if (out_len + chunk > out_size - 1) {
            chunk = out_size - 1 - out_len;
        }
        if (chunk > 0) {
            memcpy(out + out_len, body + in, chunk);
            out_len += chunk;
        }
        in += chunk;
        if (in + 2 <= body_len && body[in] == '\r' && body[in + 1] == '\n') {
            in += 2;
        }
    }
    out[out_len] = '\0';
    return (int)out_len;
}

int http_post_form_simple(const char *host, int port, const char *path,
                          const char *appcode, const char *body,
                          char *resp, size_t resp_size,
                          char *err, size_t err_size)
{
    struct hostent *he;
    struct sockaddr_in addr;
    struct timeval tv;
    int fd = -1;
    char *raw = NULL;
    char request[8192];
    int request_len;
    size_t body_len;
    size_t raw_len = 0;
    int status;
    char *header_end;
    char *json;
    size_t json_len;
    int rc = -1;

    if (host == NULL || path == NULL || appcode == NULL || body == NULL ||
        resp == NULL || resp_size == 0) {
        set_err(err, err_size, "参数为空");
        return -1;
    }
    if (port <= 0) {
        port = 80;
    }
    body_len = strlen(body);

    he = gethostbyname(host);
    if (he == NULL || he->h_addrtype != AF_INET) {
        set_err(err, err_size, "DNS 查询失败");
        return -1;
    }

    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        set_err(err, err_size, "socket 创建失败");
        return -1;
    }

    tv.tv_sec = 12;
    tv.tv_usec = 0;
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);
    memcpy(&addr.sin_addr, he->h_addr_list[0], sizeof(addr.sin_addr));

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        set_err(err, err_size, "连接服务器失败");
        goto out;
    }

    request_len = snprintf(
        request, sizeof(request),
        "POST %s HTTP/1.1\r\n"
        "Host: %s\r\n"
        "Authorization: APPCODE %s\r\n"
        "Content-Type: application/x-www-form-urlencoded; charset=UTF-8\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n"
        "\r\n"
        "%s",
        path, host, appcode, body_len, body);
    if (request_len <= 0 || (size_t)request_len >= sizeof(request)) {
        set_err(err, err_size, "请求太长");
        goto out;
    }
    if (send_all(fd, request, (size_t)request_len) != 0) {
        set_err(err, err_size, "发送请求失败");
        goto out;
    }

    raw = (char *)malloc(HTTP_RAW_MAX);
    if (raw == NULL) {
        set_err(err, err_size, "内存不足");
        goto out;
    }
    while (raw_len < HTTP_RAW_MAX - 1) {
        ssize_t n = recv(fd, raw + raw_len, HTTP_RAW_MAX - 1 - raw_len, 0);
        if (n <= 0) {
            break;
        }
        raw_len += (size_t)n;
    }
    raw[raw_len] = '\0';
    if (raw_len == 0) {
        set_err(err, err_size, "服务器没有返回");
        goto out;
    }

    header_end = strstr(raw, "\r\n\r\n");
    if (header_end == NULL) {
        set_err(err, err_size, "HTTP 响应头不完整");
        goto out;
    }
    if (sscanf(raw, "HTTP/%*d.%*d %d", &status) != 1) {
        set_err(err, err_size, "HTTP 状态行解析失败");
        goto out;
    }
    if (status != 200) {
        char msg[64];
        snprintf(msg, sizeof(msg), "HTTP %d", status);
        set_err(err, err_size, msg);
        goto out;
    }

    json = header_end + 4;
    json_len = raw_len - (size_t)(json - raw);
    if (contains_ci(raw, "Transfer-Encoding: chunked")) {
        if (decode_chunked(json, json_len, resp, resp_size) < 0) {
            set_err(err, err_size, "chunked 解码失败");
            goto out;
        }
    } else {
        if (json_len >= resp_size) {
            json_len = resp_size - 1;
        }
        memcpy(resp, json, json_len);
        resp[json_len] = '\0';
    }

    rc = 0;

out:
    if (fd >= 0) {
        close(fd);
    }
    free(raw);
    return rc;
}

#include "net_http.h"
#include "log.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>

#define HTTP_MAX_RESP   (128 * 1024)

static char *find_header(char *headers, const char *name)
{
    char *p = headers;
    size_t n = strlen(name);

    while (p != NULL && *p != '\0') {
        char *eol = strstr(p, "\r\n");
        if (eol == NULL) {
            eol = p + strlen(p);
        }
        if (strncasecmp(p, name, n) == 0 && p[n] == ':') {
            char *v = p + n + 1;
            while (*v == ' ' || *v == '\t') {
                v++;
            }
            return v;
        }
        if (*eol == '\0') {
            break;
        }
        p = eol + 2;
    }
    return NULL;
}

static int host_connect(const char *host, int port, int timeout_ms)
{
    struct addrinfo hints;
    struct addrinfo *res = NULL;
    struct addrinfo *rp;
    char portstr[16];
    int fd = -1;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    snprintf(portstr, sizeof(portstr), "%d", port);

    if (getaddrinfo(host, portstr, &hints, &res) != 0) {
        return -1;
    }

    for (rp = res; rp != NULL; rp = rp->ai_next) {
        int flags;
        int err = 0;
        socklen_t errlen = sizeof(err);
        fd_set wfds;
        struct timeval tv;

        fd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (fd < 0) {
            continue;
        }

        flags = fcntl(fd, F_GETFL, 0);
        fcntl(fd, F_SETFL, flags | O_NONBLOCK);

        if (connect(fd, rp->ai_addr, (socklen_t)rp->ai_addrlen) == 0) {
            fcntl(fd, F_SETFL, flags);
            break;
        }
        if (errno != EINPROGRESS) {
            close(fd);
            fd = -1;
            continue;
        }

        FD_ZERO(&wfds);
        FD_SET(fd, &wfds);
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;
        if (select(fd + 1, NULL, &wfds, NULL, &tv) <= 0) {
            close(fd);
            fd = -1;
            continue;
        }
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &errlen) < 0 || err != 0) {
            close(fd);
            fd = -1;
            continue;
        }
        fcntl(fd, F_SETFL, flags);
        break;
    }

    freeaddrinfo(res);
    if (fd < 0) {
        return -1;
    }

    {
        struct timeval tv;
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    }
    return fd;
}

static int send_all(int fd, const char *buf, int len)
{
    int sent = 0;
    while (sent < len) {
        int n = (int)send(fd, buf + sent, (size_t)(len - sent), 0);
        if (n > 0) {
            sent += n;
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            return -1;
        }
    }
    return 0;
}

static int read_all(int fd, char *buf, int cap, int *out_len)
{
    int total = 0;
    while (total < cap - 1) {
        int n = (int)recv(fd, buf + total, (size_t)(cap - 1 - total), 0);
        if (n > 0) {
            total += n;
        } else if (n == 0) {
            break;
        } else if (errno == EINTR) {
            continue;
        } else {
            break;
        }
    }
    buf[total] = '\0';
    *out_len = total;
    return total;
}

static char *dechunk(char *body, int len, int *out_len)
{
    char *out = (char *)malloc((size_t)len + 1);
    char *end = body + len;
    char *p = body;
    int n = 0;

    if (out == NULL) {
        return NULL;
    }

    while (p < end) {
        char *e = NULL;
        long sz = strtol(p, &e, 16);
        if (e == p || sz < 0) {
            break;
        }
        p = e;
        while (p < end && (*p == '\r' || *p == '\n')) {
            p++;
        }
        if (sz == 0) {
            break;
        }
        if (p + sz > end) {
            break;
        }
        memcpy(out + n, p, (size_t)sz);
        n += (int)sz;
        p += sz;
        while (p < end && (*p == '\r' || *p == '\n')) {
            p++;
        }
    }
    out[n] = '\0';
    *out_len = n;
    return out;
}

static int http_request(const char *method, const char *url,
                        const char *extra_headers, const char *content_type,
                        const char *body,
                        int timeout_ms, http_resp_t *resp)
{
    char host[128];
    char path[512];
    char req[2048];
    char *raw = NULL;
    char *hdr_end;
    char *p;
    int port = 80;
    int fd = -1;
    int len = 0;
    int req_len;

    memset(resp, 0, sizeof(*resp));

    if (url == NULL || strncmp(url, "http://", 7) != 0) {
        snprintf(resp->error, sizeof(resp->error),
                 "只支持 http://（HTTPS 需要 libcurl 版本）");
        return -1;
    }

    p = (char *)url + 7;
    {
        char *slash = strchr(p, '/');
        char *colon;
        size_t hlen;

        if (slash == NULL) {
            snprintf(resp->error, sizeof(resp->error), "URL 没有 path");
            return -1;
        }
        hlen = (size_t)(slash - p);
        if (hlen >= sizeof(host)) {
            snprintf(resp->error, sizeof(resp->error), "host 太长");
            return -1;
        }
        memcpy(host, p, hlen);
        host[hlen] = '\0';
        colon = strchr(host, ':');
        if (colon != NULL) {
            *colon = '\0';
            port = atoi(colon + 1);
        }
        snprintf(path, sizeof(path), "%s", slash);
    }

    if (timeout_ms <= 0) {
        timeout_ms = 8000;
    }

    fd = host_connect(host, port, timeout_ms);
    if (fd < 0) {
        snprintf(resp->error, sizeof(resp->error), "连接 %.100s:%d 失败", host, port);
        return -1;
    }

    if (body != NULL) {
        req_len = snprintf(req, sizeof(req),
                           "%s %s HTTP/1.1\r\n"
                           "Host: %s\r\n"
                           "User-Agent: carmode/1.0\r\n"
                           "Connection: close\r\n"
                           "Content-Type: %s\r\n"
                           "Content-Length: %d\r\n"
                           "%s"
                           "\r\n"
                           "%s",
                           method, path, host,
                           content_type ? content_type
                                        : "application/x-www-form-urlencoded",
                           (int)strlen(body),
                           extra_headers ? extra_headers : "",
                           body);
    } else {
        req_len = snprintf(req, sizeof(req),
                           "%s %s HTTP/1.1\r\n"
                           "Host: %s\r\n"
                           "User-Agent: carmode/1.0\r\n"
                           "Connection: close\r\n"
                           "%s"
                           "\r\n",
                           method, path, host,
                           extra_headers ? extra_headers : "");
    }

    if (req_len <= 0 || req_len >= (int)sizeof(req)) {
        snprintf(resp->error, sizeof(resp->error), "请求太长");
        close(fd);
        return -1;
    }

    if (send_all(fd, req, req_len) < 0) {
        snprintf(resp->error, sizeof(resp->error), "发送失败: %s", strerror(errno));
        close(fd);
        return -1;
    }

    raw = (char *)malloc(HTTP_MAX_RESP);
    if (raw == NULL) {
        snprintf(resp->error, sizeof(resp->error), "内存不足");
        close(fd);
        return -1;
    }
    read_all(fd, raw, HTTP_MAX_RESP, &len);
    close(fd);

    if (len <= 0) {
        snprintf(resp->error, sizeof(resp->error), "服务器没有返回数据");
        free(raw);
        return -1;
    }

    hdr_end = strstr(raw, "\r\n\r\n");
    if (hdr_end == NULL) {
        snprintf(resp->error, sizeof(resp->error), "响应头不完整");
        free(raw);
        return -1;
    }

    *hdr_end = '\0';
    resp->status = 0;
    {
        char *sp = strchr(raw, ' ');
        if (sp != NULL) {
            resp->status = atoi(sp + 1);
        }
    }

    {
        char *ct = find_header(raw, "Content-Type");
        if (ct != NULL) {
            size_t i = 0;
            while (ct[i] != '\0' && ct[i] != '\r' && i < sizeof(resp->content_type) - 1) {
                resp->content_type[i] = ct[i];
                i++;
            }
            resp->content_type[i] = '\0';
        }
    }

    {
        char *te = find_header(raw, "Transfer-Encoding");
        char *body_ptr = hdr_end + 4;
        int body_len = len - (int)(body_ptr - raw);

        if (te != NULL && strncasecmp(te, "chunked", 7) == 0) {
            resp->body = dechunk(body_ptr, body_len, &resp->body_len);
            if (resp->body == NULL) {
                snprintf(resp->error, sizeof(resp->error), "chunked 解码失败");
                free(raw);
                return -1;
            }
        } else {
            resp->body = (char *)malloc((size_t)body_len + 1);
            if (resp->body == NULL) {
                snprintf(resp->error, sizeof(resp->error), "内存不足");
                free(raw);
                return -1;
            }
            memcpy(resp->body, body_ptr, (size_t)body_len);
            resp->body[body_len] = '\0';
            resp->body_len = body_len;
        }
    }

    free(raw);
    return 0;
}

int http_get(const char *url, const char *extra_headers,
             int timeout_ms, http_resp_t *resp)
{
    return http_request("GET", url, extra_headers, NULL, NULL, timeout_ms, resp);
}

int http_post_form(const char *url, const char *extra_headers,
                   const char *form_body, int timeout_ms, http_resp_t *resp)
{
    return http_request("POST", url, extra_headers,
                        "application/x-www-form-urlencoded",
                        form_body, timeout_ms, resp);
}

int http_post_json(const char *url, const char *extra_headers,
                   const char *json_body, int timeout_ms, http_resp_t *resp)
{
    return http_request("POST", url, extra_headers,
                        "application/json",
                        json_body, timeout_ms, resp);
}

void http_resp_free(http_resp_t *resp)
{
    if (resp == NULL) {
        return;
    }
    free(resp->body);
    resp->body = NULL;
    resp->body_len = 0;
}

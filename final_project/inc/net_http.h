#ifndef __NET_HTTP_H__
#define __NET_HTTP_H__

/*
 * 极简 HTTP/1.1 客户端（明文 http://）
 *
 * 天气接口够用；支持 Content-Length 与 chunked 两种响应体。
 */

typedef struct {
    int   status;              /* HTTP 状态码，0 = 请求失败 */
    char *body;                /* malloc 的正文，调用 http_resp_free 释放 */
    int   body_len;
    char  content_type[64];
    char  error[128];
    int   timed_out;
} http_resp_t;

int  http_get(const char *url, const char *extra_headers,
              int timeout_ms, http_resp_t *resp);
int  http_post_form(const char *url, const char *extra_headers,
                    const char *form_body, int timeout_ms, http_resp_t *resp);
int  http_post_json(const char *url, const char *extra_headers,
                    const char *json_body, int timeout_ms, http_resp_t *resp);
void http_resp_free(http_resp_t *resp);

#endif

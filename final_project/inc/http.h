#ifndef __HTTP_H__
#define __HTTP_H__

#include <stddef.h>

/*
 * 从 src/http.c 的原始 socket 示例抽出来的最小 HTTP/1.1 POST 客户端。
 * 只支持明文 http://，只用于定位这类简单表单接口。
 *
 * host      : 域名，如 jmyjdwbdb.market.alicloudapi.com
 * port      : 80
 * path      : /location/baidu/iot
 * appcode   : 阿里云 APPCODE，函数自动加 Authorization 头
 * body      : application/x-www-form-urlencoded 表单
 * resp      : 输出 JSON 正文（已去掉 HTTP 头）
 * err       : 失败原因
 *
 * 返回 0 成功（HTTP 200），-1 失败。
 */
int http_post_form_simple(const char *host, int port, const char *path,
                          const char *appcode, const char *body,
                          char *resp, size_t resp_size,
                          char *err, size_t err_size);

#endif

import json
from http.server import BaseHTTPRequestHandler, HTTPServer

BODY = {
    "data": {
        "type": 2,
        "location": "121.532791,31.144450",
        "radius": 71,
        "province": "上海市",
        "city": "上海市",
        "district": "浦东新区",
        "road": "永泰路1494号",
        "pname": ["测试楼"],
        "error": 0,
    },
    "code": 200,
    "msg": "成功",
}


class H(BaseHTTPRequestHandler):
    def do_POST(self):
        n = int(self.headers.get("Content-Length", 0))
        if n:
            self.rfile.read(n)
        data = json.dumps(BODY, ensure_ascii=False).encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        self.do_POST()

    def log_message(self, fmt, *args):
        pass


HTTPServer(("127.0.0.1", 18090), H).handle_request()
print("fake bridge served one request")

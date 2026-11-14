"""Stand-in for the Node-RED webhook: prints every POST it gets."""

import sys
from http.server import BaseHTTPRequestHandler, HTTPServer


class Handler(BaseHTTPRequestHandler):
    def do_POST(self):
        length = int(self.headers.get('Content-Length') or 0)
        print('POST %s body=%d bytes' % (self.path, length), flush=True)
        self.send_response(200)
        self.end_headers()


HTTPServer(('127.0.0.1', int(sys.argv[1])), Handler).serve_forever()

#!/usr/bin/env python3
# Small stand-in for the Synology File Station Web API, for testing MeeDS in the
# emulator. Serves the folder given as argument: every top folder is a "share".
# Accounts: demo/demo (no 2FA), otp/otp (2-step code 123456, then device token).
# Usage: python3 fake-synology.py ROOT [port]
import sys, os, json, time, io, urllib.parse, secrets
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from PIL import Image

ROOT = os.path.abspath(sys.argv[1]); PORT = int(sys.argv[2]) if len(sys.argv) > 2 else 5000
SIDS = set(); DIDS = set(); TASKS = {}
INDEXED = 'photo'     # the share that Universal Search "indexed"
IMG = ('.jpg', '.jpeg', '.png', '.gif', '.bmp')

def ok(data=None): return {"success": True, "data": data or {}}
def err(code): return {"success": False, "error": {"code": code}}

def unq(v):
    v = v or ''
    if v.startswith('"') and v.endswith('"'): return json.loads(v)
    if v.startswith('['): return json.loads(v)
    return v

def real(p):
    full = os.path.abspath(os.path.join(ROOT, p.lstrip('/')))
    return full if full.startswith(ROOT) and os.path.exists(full) else None

def entry(p, full):
    st = os.stat(full)
    return {"name": os.path.basename(full), "path": p, "isdir": os.path.isdir(full),
            "additional": {"size": st.st_size, "time": {"mtime": int(st.st_mtime)}}}

class H(BaseHTTPRequestHandler):
    def log_message(self, f, *a): sys.stderr.write("fake-nas: " + (f % a) + "\n")
    def send_json(self, o):
        b = json.dumps(o).encode(); self.send_response(200)
        self.send_header('Content-Type', 'application/json; charset="UTF-8"'); self.send_header('Content-Length', str(len(b)))
        self.end_headers(); self.wfile.write(b)
    def do_POST(self):
        n = int(self.headers.get('Content-Length', 0)); body = self.rfile.read(n)
        ct = self.headers.get('Content-Type', '')
        if ct.startswith('multipart/form-data'):
            q = dict(urllib.parse.parse_qsl(urllib.parse.urlparse(self.path).query))
            bnd = ct.split('boundary=')[1].strip('"').encode()
            for part in body.split(b'--' + bnd)[1:-1]:
                head, _, data = part.partition(b'\r\n\r\n'); data = data[:-2]
                h = head.decode('utf-8', 'replace')
                name = h.split('name="')[1].split('"')[0]
                if 'filename="' in h:
                    q['_filename'] = h.split('filename="')[1].split('"')[0]; q['_data'] = data
                else:
                    q[name] = data.decode()
            return self.handle_api(q)
        self.handle_api(dict(urllib.parse.parse_qsl(body.decode())))
    def do_GET(self):
        u = urllib.parse.urlparse(self.path)
        q = dict(urllib.parse.parse_qsl(u.query))
        if u.path.endswith('query.cgi'):
            return self.send_json(ok({k: {"path": "entry.cgi", "minVersion": 1, "maxVersion": 7 if k == 'SYNO.API.Auth' else 2}
                                       for k in q.get('query', '').split(',') if k}))
        self.handle_api(q)
    def handle_api(self, q):
        api = q.get('api'); m = q.get('method')
        time.sleep(0.2)
        if api == 'SYNO.API.Auth':
            if m == 'logout': SIDS.discard(q.get('_sid')); return self.send_json(ok())
            user, pw = q.get('account'), q.get('passwd')
            if (user, pw) not in (('demo', 'demo'), ('otp', 'otp')): return self.send_json(err(400))
            d = {}
            if user == 'otp':
                if q.get('device_id') in DIDS: pass
                elif not q.get('otp_code'): return self.send_json(err(403))
                elif q.get('otp_code') != '123456': return self.send_json(err(404))
                elif q.get('enable_device_token') == 'yes':
                    did = secrets.token_hex(8); DIDS.add(did); d['did'] = did
            sid = secrets.token_hex(8); SIDS.add(sid); d['sid'] = sid
            return self.send_json(ok(d))
        if q.get('_sid') not in SIDS: return self.send_json(err(119))
        if api == 'SYNO.FileStation.List' and m == 'list_share':
            shares = [entry('/' + n, os.path.join(ROOT, n)) for n in sorted(os.listdir(ROOT)) if os.path.isdir(os.path.join(ROOT, n))]
            return self.send_json(ok({"shares": shares, "total": len(shares), "offset": 0}))
        if api == 'SYNO.FileStation.List' and m == 'list':
            p = unq(q.get('folder_path')); full = real(p)
            if not full or not os.path.isdir(full): return self.send_json(err(408))
            ft = unq(q.get('filetype')) or 'all'
            files = [entry(p.rstrip('/') + '/' + n, os.path.join(full, n)) for n in os.listdir(full)]
            files = [e for e in files if ft == 'all' or (ft == 'dir') == e['isdir']]
            key = unq(q.get('sort_by')) or 'name'; desc = unq(q.get('sort_direction')) == 'desc'
            f = {'name': lambda e: e['name'].lower(), 'size': lambda e: e['additional']['size'],
                 'mtime': lambda e: e['additional']['time']['mtime']}.get(key, lambda e: e['name'].lower())
            files.sort(key=f, reverse=desc)
            off = int(q.get('offset', 0)); lim = int(q.get('limit', 0)) or len(files)
            return self.send_json(ok({"files": files[off:off + lim], "total": len(files), "offset": off}))
        if api == 'SYNO.FileStation.Thumb':
            p = unq(q.get('path')); full = real(p)
            if not full or not full.lower().endswith(IMG):
                self.send_response(404); self.end_headers(); return
            px = {'small': 120, 'medium': 320, 'large': 1280}.get(q.get('size'), 120)
            im = Image.open(full).convert('RGB'); im.thumbnail((px, px))
            b = io.BytesIO(); im.save(b, 'JPEG', quality=85); b = b.getvalue()
            self.send_response(200); self.send_header('Content-Type', 'image/jpeg'); self.send_header('Content-Length', str(len(b)))
            self.end_headers(); self.wfile.write(b); return
        if api == 'SYNO.FileStation.Download':
            p = unq(q.get('path')); p = p[0] if isinstance(p, list) else p; full = real(p)
            if not full or os.path.isdir(full): return self.send_json(err(408))
            size = os.path.getsize(full)
            self.send_response(200); self.send_header('Content-Type', 'application/octet-stream')
            self.send_header('Content-Length', str(size)); self.end_headers()
            with open(full, 'rb') as fh:
                while True:
                    c = fh.read(65536)
                    if not c: break
                    self.wfile.write(c)
                    if size > 2_000_000: time.sleep(0.05)   # slow, to see the progress bar
            return
        if api == 'SYNO.FileStation.Upload':
            p = q.get('path'); full = real(p)
            if not full or not os.path.isdir(full): return self.send_json(err(408))
            dest = os.path.join(full, q['_filename'])
            if os.path.exists(dest) and q.get('overwrite') != 'true':
                return self.send_json(ok({"blSkip": True, "skip": True, "file": q['_filename']}))
            time.sleep(min(3, len(q['_data']) / 2e6))
            open(dest, 'wb').write(q['_data'])
            return self.send_json(ok({"blSkip": False, "file": q['_filename'], "pid": 1, "progress": 1}))
        if api == 'SYNO.FileStation.CreateFolder':
            par = unq(q.get('folder_path'))[0]; name = unq(q.get('name'))[0]; full = real(par)
            if not full: return self.send_json(err(408))
            dest = os.path.join(full, name)
            if os.path.exists(dest): return self.send_json(err(1100) if False else {"success": False, "error": {"code": 1100, "errors": [{"code": 414, "path": par + '/' + name}]}})
            os.mkdir(dest)
            return self.send_json(ok({"folders": [entry(par + '/' + name, dest)]}))
        if api == 'SYNO.FileStation.Rename':
            p = unq(q.get('path'))[0]; name = unq(q.get('name'))[0]; full = real(p)
            if not full: return self.send_json(err(408))
            dest = os.path.join(os.path.dirname(full), name)
            if os.path.exists(dest): return self.send_json({"success": False, "error": {"code": 1200, "errors": [{"code": 414, "path": p}]}})
            os.rename(full, dest)
            return self.send_json(ok({"files": [{"name": name}]}))
        if api == 'SYNO.FileStation.Delete':
            if m == 'start':
                p = unq(q.get('path'))[0]; full = real(p)
                if not full: return self.send_json(err(408))
                import shutil
                (shutil.rmtree if os.path.isdir(full) else os.remove)(full)
                return self.send_json(ok({"taskid": "del1"}))
            return self.send_json(ok({"finished": True, "progress": 1}))
        if api == 'SYNO.FileStation.Search':
            if m == 'start':
                folders = unq(q.get('folder_path')); pat = unq(q.get('pattern')).lower()
                hits = []
                for f in folders:
                    base = real(f)
                    for dp, dns, fns in os.walk(base):
                        for n in dns + fns:
                            if pat in n.lower():
                                full = os.path.join(dp, n); hits.append(entry('/' + os.path.relpath(full, ROOT), full))
                tid = secrets.token_hex(4); TASKS[tid] = (time.time(), hits)
                return self.send_json(ok({"taskid": tid}))
            if m == 'list':
                t0, hits = TASKS.get(unq(q.get('taskid')), (0, []))
                # results appear over 4 seconds, like a slow disk scan
                frac = min(1.0, (time.time() - t0) / 4); avail = hits[:int(len(hits) * frac)]
                off = int(q.get('offset', 0)); lim = int(q.get('limit', 100))
                return self.send_json(ok({"files": avail[off:off + lim], "total": len(avail), "offset": off, "finished": frac >= 1}))
            return self.send_json(ok())
        if api == 'SYNO.Finder.FileIndexing.Folder':
            return self.send_json(ok({"folder": [{"path": "/volume1/" + INDEXED, "name": INDEXED}]}))
        if api == 'SYNO.Finder.FileIndexing.Search':
            kw = unq(q.get('keyword')).lower(); hits = []
            for dp, dns, fns in os.walk(os.path.join(ROOT, INDEXED)):
                for n in dns + fns:
                    if kw in n.lower():
                        full = os.path.join(dp, n); st = os.stat(full)
                        hits.append({"SYNOMDSharePath": '/' + os.path.relpath(full, ROOT), "SYNOMDFSName": n,
                                     "SYNOMDFSSize": st.st_size, "SYNOMDIsDir": "y" if os.path.isdir(full) else "n",
                                     "SYNOMDContentModificationDate": int(st.st_mtime)})
            fr = int(q.get('from', 0)); sz = int(q.get('size', 100))
            return self.send_json(ok({"hits": hits[fr:fr + sz], "total": len(hits)}))
        self.send_json(err(103))

srv = ThreadingHTTPServer(('0.0.0.0', PORT), H)
if len(sys.argv) > 3:          # HTTPS: certificate+key file (self-signed, like a NAS)
    import ssl
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); ctx.load_cert_chain(sys.argv[3])
    srv.socket = ctx.wrap_socket(srv.socket, server_side=True)
srv.serve_forever()

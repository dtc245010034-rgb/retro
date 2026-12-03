"""Điều khiển Chrome headless qua CDP (chỉ cần websocket-client). Dùng thư mục hồ sơ tạm, không đụng Chrome của người dùng."""
import base64, json, os, shutil, subprocess, tempfile, time, urllib.request
import websocket

CHROME = shutil.which('google-chrome') or shutil.which('chromium') or shutil.which('chromium-browser')

class Chrome:
    def __init__(self, port=9333, w=1280, h=800):
        self.tmp = tempfile.mkdtemp(prefix='retro-chrome-')
        self.p = subprocess.Popen([CHROME, '--headless=new', '--disable-gpu', '--no-first-run', '--no-default-browser-check',
            '--hide-scrollbars', '--remote-allow-origins=*', f'--remote-debugging-port={port}', f'--user-data-dir={self.tmp}',
            '--allow-file-access-from-files', f'--window-size={w},{h}', 'about:blank'],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for _ in range(60):
            try:
                tabs = json.load(urllib.request.urlopen(f'http://127.0.0.1:{port}/json'))
                page = [t for t in tabs if t['type'] == 'page'][0]
                break
            except Exception:
                time.sleep(.25)
        else:
            raise RuntimeError('Chrome không khởi động')
        self.ws = websocket.create_connection(page['webSocketDebuggerUrl'], max_size=None)
        self.n = 0
        self.errors = []
        self.send('Page.enable'); self.send('Runtime.enable')

    def send(self, method, **params):
        self.n += 1; i = self.n
        self.ws.send(json.dumps({'id': i, 'method': method, 'params': params}))
        while True:
            m = json.loads(self.ws.recv())
            if m.get('method') == 'Runtime.exceptionThrown':
                self.errors.append(m['params']['exceptionDetails'].get('exception', {}).get('description', 'lỗi JS'))
            if m.get('method') == 'Runtime.consoleAPICalled' and m['params']['type'] == 'error':
                self.errors.append(' '.join(str(a.get('value', a.get('description', ''))) for a in m['params']['args']))
            if m.get('id') == i:
                if 'error' in m: raise RuntimeError(m['error'])
                return m.get('result', {})

    def size(self, w, h, dpr=1):
        self.send('Emulation.setDeviceMetricsOverride', width=w, height=h, deviceScaleFactor=dpr, mobile=False)

    def goto(self, url, wait=.6):
        self.send('Page.navigate', url=url); time.sleep(wait)
        self.js('document.fonts.ready.then(()=>1)', await_=True)

    def js(self, expr, await_=False):
        r = self.send('Runtime.evaluate', expression=expr, returnByValue=True, awaitPromise=await_)
        if 'exceptionDetails' in r: raise RuntimeError(r['exceptionDetails'])
        return r['result'].get('value')

    def shot(self, path, clip=None, full=False):
        p = dict(format='png', captureBeyondViewport=full)
        if clip: p['clip'] = dict(x=clip[0], y=clip[1], width=clip[2], height=clip[3], scale=1)
        d = self.send('Page.captureScreenshot', **p)['data']
        with open(path, 'wb') as f: f.write(base64.b64decode(d))

    def key(self, key, down=True, up=True):
        code = {'ArrowUp': 38, 'ArrowDown': 40, 'Enter': 13}[key]
        if down: self.send('Input.dispatchKeyEvent', type='rawKeyDown', key=key, windowsVirtualKeyCode=code)
        if up: self.send('Input.dispatchKeyEvent', type='keyUp', key=key, windowsVirtualKeyCode=code)

    def close(self):
        try: self.ws.close()
        finally:
            self.p.terminate()
            try: self.p.wait(5)
            except Exception: self.p.kill()
            shutil.rmtree(self.tmp, ignore_errors=True)

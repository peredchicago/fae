"""Video quality fitted to the player, on the real libraries: py -3.12 tests/ui/video_cap_e2e.py <app folder> <work folder>
<app folder> holds a preview build (portable) and is WIPED of its profile files. Needs the network: hls.js, dash.js and
Shaka from a public CDN, two public test streams. For each: a small player, the player enlarged, a quality picked by hand;
the same page with the setting off. YouTube: a video in a small frame of another site."""
import http.server, os, shutil, sys, threading, time
from pathlib import Path

src = (Path(__file__).parent / 'containers_e2e.py').read_text(encoding='utf-8')
exec(src[:src.index('def state(fae, target):')].replace("'twitch.tv' in t['url']", "'127.0.0.1' in t['url']").replace('PORT = 9333', 'PORT = 9374'))
exec(src[src.index('def clean():'):src.index('OUT.mkdir(')])
OUT.mkdir(parents=True, exist_ok=True)
CDN = 'https://cdn.jsdelivr.net/npm/'; HLS = 'https://test-streams.mux.dev/x36xhzz/x36xhzz.m3u8'; DASH = 'https://dash.akamaized.net/akamai/bbb_30fps/bbb_30fps.mpd'
VIDEO = '<!doctype html><title>%s</title><body style="margin:0"><video id=v muted autoplay playsinline style="width:320px;height:180px;background:#000"></video><script src="' + CDN + '%s"></script><script>%s</script>'
PAGES = {
    '/hls': VIDEO % ('hls', 'hls.js@1.5.17/dist/hls.min.js', f"const p=new Hls({{abrEwmaDefaultEstimate:5e7}});p.loadSource('{HLS}');p.attachMedia(v);window.hand=()=>{{p.currentLevel=p.levels.reduce((b,l,i)=>l.height>p.levels[b].height?i:b,0)}}"),
    '/dash4': VIDEO % ('dash4', 'dashjs@4.7.4/dist/dash.all.min.js', f"const p=dashjs.MediaPlayer().create();p.initialize(v,'{DASH}',true);window.hand=()=>{{p.updateSettings({{streaming:{{abr:{{autoSwitchBitrate:{{video:false}}}}}}}});p.setQualityFor('video',p.getBitrateInfoListFor('video').length-1,true)}}"),
    '/dash5': VIDEO % ('dash5', 'dashjs@5.0.0/dist/modern/umd/dash.all.min.js', f"const p=dashjs.MediaPlayer().create();p.initialize(v,'{DASH}',true);window.hand=()=>{{p.updateSettings({{streaming:{{abr:{{autoSwitchBitrate:{{video:false}}}}}}}});const r=p.getRepresentationsByType('video');p.setRepresentationForTypeById('video',r.reduce((a,b)=>b.height>a.height?b:a).id,true)}}"),
    '/shaka': VIDEO % ('shaka', 'shaka-player@4.11.7/dist/shaka-player.compiled.js', f"const p=new shaka.Player();p.attach(v).then(()=>p.load('{DASH}'));p.configure({{abr:{{defaultBandwidthEstimate:5e7}}}});window.hand=()=>{{p.configure({{abr:{{enabled:false}}}});p.selectVariantTrack(p.getVariantTracks().reduce((a,b)=>b.height>a.height?b:a),true)}}"),
    '/youtube': '<!doctype html><title>youtube</title><iframe width=426 height=240 allow=autoplay src="https://www.youtube.com/embed/aqz-KE-bpKQ?autoplay=1&mute=1"></iframe>',
}


class Page(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        body = PAGES.get(self.path, '').encode(); self.send_response(200 if body else 404); self.send_header('Content-Type', 'text/html'); self.send_header('Content-Length', str(len(body))); self.end_headers()
        try: self.wfile.write(body)
        except OSError: pass

    def log_message(self, *a): pass


server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Page); server.daemon_threads = True
threading.Thread(target=server.serve_forever, daemon=True).start(); SITE = f'http://127.0.0.1:{server.server_port}'


def start(cap):
    clean(); (APP / 'ui-language').write_bytes(b'browser-ui-language 1\nlanguage=en\n')
    (APP / 'settings').write_bytes(f'browser-settings 1\nconfirm-close-tabs=0\nrestore-tabs=1\nautoplay=allowed\nyoutube-cap={cap}\n'.encode())
    (APP / 'session').write_bytes(f'browser-session-2\n0\n1\n"{SITE}/hls"\n'.encode()); return Fae()


def played(fae, t, seconds, want=None):
    """The highest picture height of the last six seconds, or the first one `want` accepts."""
    top = 0
    for i in range(seconds):
        time.sleep(1); now = fae.js(t, 'v.videoHeight') or 0
        if i >= seconds - 6: top = max(top, now)
        if want and want(now): return now
    return top


def go(fae, t, path): fae.js(t, f'location.href="{SITE}{path}";1'); time.sleep(3)


for cap in (1, 0):
    fae = start(cap)
    try:
        t = fae.wait_pages(1)[0]['targetId']; dpr = fae.js(t, 'devicePixelRatio'); limit = 180 * dpr * 2
        for path in ('/hls', '/dash4', '/dash5', '/shaka'):
            name = path[1:]; go(fae, t, path); small = played(fae, t, 25); moving = bool(fae.js(t, 'v.currentTime>3&&!v.error'))
            if not cap: check(moving and small > limit, f'setting off, {name}: {small}p, as the site wants'); continue
            check(moving and 0 < small <= limit, f'{name}: a 180 px player (x{dpr}) plays {small}p')
            fae.js(t, "v.style.width='100vw';v.style.height='100vh';1"); big = played(fae, t, 45, lambda h: h > small); check(big > small, f'{name}: enlarged, {big}p')
            go(fae, t, path); time.sleep(6); fae.js(t, 'hand();1'); hand = played(fae, t, 30, lambda h: h >= 1080); time.sleep(12); kept = fae.js(t, 'v.videoHeight')
            check(hand >= 1080 and kept == hand, f'{name}: picked by hand in the small player, {hand}p, still {kept}p after 12 s')
        if cap:
            go(fae, t, '/youtube'); time.sleep(15); frame = next((x for x in fae.cdp.call('Target.getTargets')['targetInfos'] if 'youtube.com/embed' in x['url']), None); check(frame is not None, 'the YouTube frame is there')
            if frame:
                high = fae.js(frame['targetId'], '(document.querySelector("video")||{}).videoHeight') or 0
                check(fae.js(frame['targetId'], 'typeof __faeCap') == 'function' and 0 < high <= 240 * dpr * 2, f'YouTube in another site, 240 px high: script there, {high}p'); fae.shot('youtube')
        fae.close()
    finally:
        if fae.p.poll() is None: fae.p.kill()
print(f'{len(failed)} failed'); sys.exit(1 if failed else 0)

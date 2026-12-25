"""Start-up probe: py -3.12 startprobe.py <build dir> <label> [--inplace] [--net-secs 30]
Default: copies the build's payload (fae.exe, WebView2Loader.dll, version.json, assets) into a throw-away folder
build/m11-tests/run-<label> (a really new profile), starts it on its home page, and reads, 20 s after the start, the
private memory of fae.exe and of its whole process tree; then every TCP connection seen from the start to --net-secs (polled) of the tree
(Get-NetTCPConnection) with the remote names Windows knows (DNS cache, reverse lookup), and the start-up log lines of
agents and updates. --inplace: runs the build where it is (its own test profile). Only the PIDs it started are stopped.
Writes build/m11-tests/start-<label>.json.
"""
import json, os, shutil, subprocess, sys, time
import psutil

SRC, LABEL = os.path.abspath(sys.argv[1]), sys.argv[2]
INPLACE = '--inplace' in sys.argv
NET = float(sys.argv[sys.argv.index('--net-secs') + 1]) if '--net-secs' in sys.argv else 30
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
OUTDIR = os.path.join(ROOT, 'build', 'm11-tests')
PAYLOAD = ['fae.exe', 'WebView2Loader.dll', 'version.json', 'assets']


def ps(cmd):
    return subprocess.run(['powershell', '-NoProfile', '-Command', cmd], capture_output=True, text=True, encoding='utf-8',
                          errors='replace', creationflags=0x08000000).stdout


def tree(root):
    out = [root]
    try: out += root.children(recursive=True)
    except psutil.Error: pass
    return out


def private_mb(p):
    try: return p.memory_info().private / 1048576
    except psutil.Error: return 0.0


def main():
    if INPLACE: run = SRC
    else:
        run = os.path.join(OUTDIR, 'run-' + LABEL)
        if os.path.exists(run): shutil.rmtree(run)
        os.makedirs(run)
        for name in PAYLOAD:
            s = os.path.join(SRC, name)
            (shutil.copytree if os.path.isdir(s) else shutil.copy2)(s, os.path.join(run, name))
    log = os.path.join(run, 'prototype.log'); log_start = os.path.getsize(log) if os.path.exists(log) else 0
    proc = subprocess.Popen([os.path.join(run, 'fae.exe')], cwd=run)
    me = psutil.Process(proc.pid); born = me.create_time(); seen = {}
    res = {'label': LABEL, 'dir': run, 'exe_bytes': os.path.getsize(os.path.join(run, 'fae.exe'))}
    try:
        t0 = time.time(); conns, keys, pids = [], set(), []

        def poll():   # every TCP connection of the tree now (each ~2 s: a short-lived one is seen too)
            for p in tree(me): seen.setdefault(p.pid, p)
            pids[:] = sorted(seen)
            now = json.loads(ps('Get-NetTCPConnection -OwningProcess %s -ErrorAction SilentlyContinue | '
                                'Select-Object OwningProcess,LocalPort,RemoteAddress,RemotePort,State | ConvertTo-Json -Compress'
                                % ','.join(map(str, pids))) or '[]')
            for c in ([now] if isinstance(now, dict) else now):
                k = (c['OwningProcess'], c['RemoteAddress'], c['RemotePort'], c['LocalPort'])
                if k not in keys: keys.add(k); c['seen_at_s'] = round(time.time() - t0); conns.append(c)
        while time.time() - t0 < 20: poll(); time.sleep(.5)
        procs = tree(me)
        rows = sorted(((p.pid, p.name(), round(private_mb(p), 1)) for p in procs), key=lambda r: -r[2])
        res['mem_20s'] = {'fae.exe': round(private_mb(me), 1), 'tree_total': round(sum(r[2] for r in rows), 1),
                          'processes': len(rows), 'rows': rows}
        print('memoire privee a 20 s : fae.exe %.1f Mo, arbre %.1f Mo (%d processus)'
              % (res['mem_20s']['fae.exe'], res['mem_20s']['tree_total'], len(rows)))
        while time.time() - t0 < NET: poll(); time.sleep(.5)
        remote = sorted({c['RemoteAddress'] for c in conns if c['RemoteAddress'] not in ('0.0.0.0', '::', '127.0.0.1', '::1')})
        names = {}
        if remote:
            cache = json.loads(ps('Get-DnsClientCache | Select-Object Entry,Data | ConvertTo-Json -Compress') or '[]')
            if isinstance(cache, dict): cache = [cache]
            for ip in remote:
                found = sorted({c['Entry'] for c in cache if c.get('Data') == ip})
                ptr = ps("(Resolve-DnsName -Type PTR -QuickTimeout -ErrorAction SilentlyContinue %s).NameHost" % ip).split()
                names[ip] = {'dns_cache': found, 'ptr': ptr}
        res['net'] = {'at_s': NET, 'pids': pids, 'connections': conns, 'remote_names': names}
        print('connexions TCP de l\'arbre, du lancement a %d s : %d (%d adresses distantes)' % (NET, len(conns), len(remote)))
        for c in conns: print('  pid %-6s %s:%s %s (a %s s)' % (c['OwningProcess'], c['RemoteAddress'], c['RemotePort'], c['State'], c['seen_at_s']))
        for ip, n in names.items(): print('  %s -> cache DNS %s, PTR %s' % (ip, n['dns_cache'] or '-', n['ptr'] or '-'))
    finally:
        if me.is_running() and me.create_time() == born: me.terminate()
        time.sleep(3)
        for p in seen.values():
            try:
                if p.is_running(): p.kill()   # psutil checks the create time: only processes of this run
            except psutil.Error: pass
    text = ''
    if os.path.exists(log):
        with open(log, 'rb') as f: f.seek(log_start); text = f.read().decode('utf-8', 'replace')
    res['log_agents_updates'] = [l for l in text.splitlines() if l.startswith(('AGENTS', 'UPDATE', 'ACP', 'CHAT', 'ANNOT'))]
    print('journal, lignes agents / mises a jour : %d' % len(res['log_agents_updates']))
    for l in res['log_agents_updates']: print('  ' + l)
    os.makedirs(OUTDIR, exist_ok=True)
    json.dump(res, open(os.path.join(OUTDIR, 'start-%s.json' % LABEL), 'w', encoding='utf-8'), indent=1, ensure_ascii=False)


if __name__ == '__main__':
    main()

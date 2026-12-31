"""A match between two real computers over the network between them, joined by a room code as players do: a
pc_seat.py on this Windows PC and one on a Linux host with an NVIDIA GPU (in a container, the same Windows program
under Wine, or the Linux release with --remote-zip), then what the two recorded compared frame by frame, and the lag each player had.

  python -I two_pc.py --game-zip <release zip> --rom <ROM here> --remote-rom <ROM there> --game-id <id>
      --ssh <host> --remote <folder there> --out <folder here>
      --pads-host script:<file> [--pads-join random:2] [--host local|remote] [--seconds 300] [--title-only]
      [--remote-zip <the release's Linux .tar.gz>] [--local-window 1280x720] [--remote-window 1280x720] [--env NAME=VALUE]... [--image <image>]
      [--host-save <file>] [--local-config <folder>] [--remote-config <folder>] [--more-rom <file here>=<file there>=<name>]...
      [--local-run "<command that runs the rest>"] [--remote-run "<the same, with {docker} in it>"] [--check]

Each side can be started through a queue's command (--local-run, --remote-run): the match waits for both. Two players
rarely have the same settings: each side's general.json, graphics.json and sound.json come from its --config folder,
whatever it leaves out being the game's default. Random pads never press Start, so a match where both players have them
only loops the intro and the title: one player needs a script (or a recording) that starts a party, unless --title-only
says that is all the run is about. The report's "scenes" are the ones the game went through, with the frame: read them
(and look at the pictures) before calling a run play. --more-rom: a program that needs more games than one. --check
only compares what a run left in --out. The report is <out>/report.json.
"""
import argparse
import json
import os
import shlex
import shutil
import subprocess
import sys
import time
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import lag  # noqa: E402
import np_record  # noqa: E402


def pct(v, p):
    v = sorted(v)
    return v[min(len(v) - 1, int(round(p / 100.0 * (len(v) - 1))))] if v else None


def own_lag(path, fps_period_ms=1000 / 60.0):
    """One player's lag, by that computer's own clock (two computers share none): from handing over the pads to playing
    the frame that carries them, the time its frames came late, and the time it waited for the other's pads."""
    f = lag.load(path)
    c = f['frames']
    if len(c) < 600:
        return {'frames': len(c), 'error': 'too few frames'}
    c = {t: v for t, v in c.items() if t >= 300}  # the start's own settling
    press = [(c[t + v[2]][1] - v[0]) / 1000.0 for t, v in c.items() if t + v[2] in c]
    gaps = [(c[t + 1][1] - c[t][1]) / 1000.0 for t in sorted(c) if t + 1 in c]
    period = pct(gaps, 50)
    late = [g - period for g in gaps if g - period > lag.STALL_MS]
    minutes = sum(gaps) / 60000.0
    delays = {}
    for v in c.values():
        delays[v[2]] = delays.get(v[2], 0) + 1
    return {'frames': len(c), 'minutes': round(minutes, 2), 'restarts': f['restarts'],
            'frame_ms_p50': round(period, 2), 'fps_mean': round(len(gaps) / (minutes * 60), 2),
            'delay_frames': delays, 'press_ms_p50': round(pct(press, 50), 1), 'press_ms_p95': round(pct(press, 95), 1),
            'press_ms_max': round(max(press), 1),
            'late_frames': len(late), 'late_over_50ms': sum(g > 50 for g in late), 'late_ms_max': round(max(late or [0]), 1),
            'late_ms_per_min': round(sum(late) / minutes, 1),
            'wait_ms_p50': round(pct([(v[1] - v[0]) / 1000.0 for v in c.values()], 50), 2),
            'wait_ms_p95': round(pct([(v[1] - v[0]) / 1000.0 for v in c.values()], 95), 2)}


def report(out):
    r = {}
    recs = []
    for side in ('local', 'remote'):
        d = os.path.join(out, side)
        s = {}
        try:
            with open(os.path.join(d, 'state.txt')) as f:
                s['state'] = f.read()
        except OSError:
            s['state'] = 'nothing came back'
        if os.path.exists(os.path.join(d, 'lag.txt')):
            s['lag'] = own_lag(os.path.join(d, 'lag.txt'))
        if os.path.exists(os.path.join(d, 'match.rec')):
            recs.append(np_record.load(os.path.join(d, 'match.rec')))
        try:
            with open(os.path.join(d, 'overlays.txt')) as f:  # the game's hook writes it: <frame> <scene>
                s['scenes'] = ' '.join('%s:%s' % tuple(x.split()[:2]) for x in f if len(x.split()) > 1)
        except OSError:
            s['scenes'] = ''
        s['desync_dumps'] = sorted(n for n in (os.listdir(d) if os.path.isdir(d) else [])
                                   if 'desync' in n.lower() or n.endswith('.rdram'))
        r[side] = s
    if len(recs) == 2:
        r['same'], lines = np_record.compare(recs)
        r['compare'] = lines
        r['matches'] = [len(x['matches']) for x in recs]
    else:
        r['same'], r['compare'] = False, ['%d of 2 recordings' % len(recs)]
    r['ok'] = r['same'] and all(r[s]['state'] == 'done' and not r[s]['desync_dumps'] for s in ('local', 'remote'))
    with open(os.path.join(out, 'report.json'), 'w') as f:
        json.dump(r, f, indent=1)
    print(json.dumps(r, indent=1))
    return r['ok']


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--out', required=True)
    ap.add_argument('--check', action='store_true')
    for a in ('--game-zip', '--rom', '--remote-rom', '--game-id', '--ssh', '--remote', '--local-config', '--remote-config'):
        ap.add_argument(a, default='')
    ap.add_argument('--remote-zip', default='', help='the archive the other side plays (a .tar.gz: the Linux program); none: --game-zip')
    ap.add_argument('--host', choices=('local', 'remote'), default='local')
    ap.add_argument('--seconds', type=float, default=300)
    ap.add_argument('--shot-every', type=float, default=60, help='s between pictures: one stops a game under Wine for 0.1-0.2 s')
    ap.add_argument('--pads-host', default='')
    ap.add_argument('--pads-join', default='random:2')
    ap.add_argument('--title-only', action='store_true', help='no player starts a party')
    ap.add_argument('--local-window', default='1280x720')
    ap.add_argument('--remote-window', default='1280x720')
    ap.add_argument('--host-save', default='', help='the save the match is played on; none: a new player\'s')
    ap.add_argument('--env', action='append', default=[])
    ap.add_argument('--more-rom', action='append', default=[], help='<file here>=<file there>=<name in the game\'s folder>')
    ap.add_argument('--image', default='')
    ap.add_argument('--docker-args', default='--gpus all --cpus 6 --memory 6g --shm-size 1g')
    ap.add_argument('--local-run', default='')
    ap.add_argument('--remote-run', default='')
    ap.add_argument('--wait', type=float, default=3600, help='for both to start')
    o = ap.parse_args()
    out = os.path.abspath(o.out)
    if o.check:
        return 0 if report(out) else 1
    o.pads_host = o.pads_host or 'random:1'
    if not o.title_only and all(p.startswith('random:') for p in (o.pads_host, o.pads_join)):
        sys.exit('random pads never press Start, so nobody would leave the title: give one player a script, or --title-only')
    if os.path.exists(out):
        sys.exit('%s is there already' % out)
    os.makedirs(out)
    name = os.path.basename(out)

    def archive(path):  # its name, the folder in it and the program in that
        n = os.path.basename(path)
        if n.endswith('.tar.gz'):
            return n, n[:-7], n.split('-')[0]
        return n, n[:-4], n.split('-')[0] + '.exe'
    zname, top, exe = archive(o.game_zip)
    far_zip, far_top, far_exe = archive(o.remote_zip or o.game_zip)
    with zipfile.ZipFile(o.game_zip) as z:
        z.extractall(os.path.join(out, 'game'))
    far = '%s/runs/%s' % (o.remote.rstrip('/'), name)

    def ssh(cmd, **kw):
        return subprocess.run(['ssh', o.ssh, cmd], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, **kw)

    def scp(*a):
        subprocess.run(['scp', '-q', '-r', *a], check=True)

    r = ssh('mkdir -p %s/runs %s/tools && cd %s && (test -d games/%s || (test -f zips/%s && '
            'mkdir -p games && cd games && %s ../zips/%s%s)) && test -f games/%s/%s && '
            'mkdir %s %s/remote && echo ok' % (
                o.remote, o.remote, o.remote, far_top, far_zip, *(('tar xzf', far_zip, '') if far_zip.endswith('.tar.gz')
                else ('python3 -m zipfile -e', far_zip, ' .')), far_top, far_exe, far, far))
    if 'ok' not in r.stdout:
        sys.exit('the remote side has no game: %s' % r.stderr)
    scp(os.path.join(HERE, 'pc_seat.py'), os.path.join(HERE, 'pc_seat.sh'), '%s:%s/tools/' % (o.ssh, o.remote))
    if o.remote_config:
        scp(o.remote_config, '%s:%s/config' % (o.ssh, far))

    if o.host_save and o.host == 'remote':
        scp(o.host_save, '%s:%s/save.bin' % (o.ssh, far))

    far_pads = o.pads_host if o.host == 'remote' else o.pads_join
    if far_pads.startswith('script:'):
        scp(far_pads[7:], '%s:%s/pads.txt' % (o.ssh, far))
        far_pads = 'script:/work/runs/%s/pads.txt' % name
    near_pads = o.pads_host if o.host == 'local' else o.pads_join

    def seat(where):
        role = 'host' if o.host == where else 'join'
        a = [role, '--exe', exe if where == 'local' else far_exe, '--game-id', o.game_id, '--seconds', str(o.seconds), '--shot-every', str(o.shot_every), '--name',
             'Host' if role == 'host' else 'Guest', '--pads', near_pads if where == 'local' else far_pads,
             '--window', o.local_window if where == 'local' else o.remote_window]
        for e in o.env:
            a += ['--env', e]
        return a

    here = [sys.executable, '-I', os.path.join(HERE, 'pc_seat.py')] + seat('local') + [
        '--game', os.path.join(out, 'game', top), '--rom', os.path.abspath(o.rom), '--out', os.path.join(out, 'local')]
    if o.host_save and o.host == 'local':
        here += ['--save', os.path.abspath(o.host_save)]
    if o.local_config:
        here += ['--config', os.path.abspath(o.local_config)]
    more = [m.split('=') for m in o.more_rom]
    for file, _, n in more:
        here += ['--more-rom', '%s=%s' % (os.path.abspath(file), n)]
    there = ['docker', 'run'] + shlex.split(o.docker_args) + [
        '-v', '%s:/work' % o.remote, '-v', '%s:/rom.z64:ro' % o.remote_rom] + [
        a for i, (_, file, _n) in enumerate(more) for a in ('-v', '%s:/rom%d.z64:ro' % (file, i))] + [
        o.image, 'bash', '/work/tools/pc_seat.sh'] + seat('remote') + ['--game', '/work/games/' + far_top, '--rom', '/rom.z64', '--out', '/work/runs/%s/remote' % name]
    for i, (_, _file, n) in enumerate(more):
        there += ['--more-rom', '/rom%d.z64=%s' % (i, n)]
    if o.host_save and o.host == 'remote':
        there += ['--save', '/work/runs/%s/save.bin' % name]
    if o.remote_config:
        there += ['--config', '/work/runs/%s/config' % name]
    docker = shlex.join(there)
    local_cmd = (shlex.split(o.local_run) + here) if o.local_run else here
    remote_cmd = ([a.replace('{docker}', docker) for a in shlex.split(o.remote_run)] if o.remote_run
                  else ['ssh', o.ssh, docker.replace('docker run', 'docker run --rm', 1)])
    jobs = {}

    def launch(side, cmd):
        jobs[side] = subprocess.Popen(cmd, stdout=open(os.path.join(out, side + '-run.log'), 'w'),
                                      stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)

    def get(side, file):
        if side == 'local':
            try:
                with open(os.path.join(out, 'local', file)) as f:
                    return f.read().strip()
            except OSError:
                return ''
        return ssh('cat %s/remote/%s 2>/dev/null' % (far, file)).stdout.strip()

    def put(side, file, text):
        if side == 'local':
            path = os.path.join(out, 'local', file)
            os.makedirs(os.path.dirname(path), exist_ok=True)  # its run may never have started
            with open(path + '.new', 'w') as f:
                f.write(text)
            os.replace(path + '.new', path)
        else:
            # the container's user owns the folder's files, this one the folder
            ssh('printf %%s %s > %s/remote/%s' % (shlex.quote(text), far, file))

    guest = 'remote' if o.host == 'local' else 'local'
    failed = ''

    def until(what, ready, seconds):
        nonlocal failed
        end = time.time() + seconds
        while time.time() < end and not failed:
            r = ready()
            if r:
                return r
            for s in jobs:
                st = get(s, 'state.txt')
                if st.startswith('failed') or jobs[s].poll() is not None and st != 'done':
                    failed = '%s side: %s (waiting for %s)' % (s, st or 'its run ended', what)
            time.sleep(1)
        failed = failed or 'no %s in %d s' % (what, seconds)
        return None

    # one after the other: a queue here can hold the local run for longer than the remote one may stay up
    launch('local', local_cmd)
    until('the local side', lambda: get('local', 'state.txt'), o.wait)
    if not failed:
        launch('remote', remote_cmd)
    code = not failed and until('code', lambda: get(o.host, 'code.txt'), o.wait)
    if code:
        if until('the guest\'s online screen', lambda: get(guest, 'state.txt') == 'window', o.wait):
            put(guest, 'join.txt', code)
        if not failed and until('the guest in the room', lambda: get(guest, 'state.txt') == 'room', 180):
            put(o.host, 'start.txt', 'go')
            until('the match', lambda: get('local', 'state.txt') == get('remote', 'state.txt') == 'match', 180)
            if not failed:
                print('the match runs', flush=True)
                time.sleep(o.seconds)
    print(failed or 'played', flush=True)
    for s in ('local', 'remote'):
        if failed:
            put(s, 'stop.txt', failed)
    for s, j in jobs.items():
        try:
            j.wait(180)
        except subprocess.TimeoutExpired:
            print('the %s side is still running' % s)
    scp('%s:%s/remote' % (o.ssh, far), out)
    ssh('rm -r %s' % far)
    shutil.rmtree(os.path.join(out, 'game'), ignore_errors=True)
    return 0 if report(out) and not failed else 1


if __name__ == '__main__':
    sys.exit(main())

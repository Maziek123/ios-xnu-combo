#!/usr/bin/env python3
"""
op2watch.py: read the phone's USB console (CDC-ACM, bsd/dev/op2_usb.c) live, keep every byte, and print one line
per PROBLEM (2026-12-08). Meant to run under Claude Code's Monitor tool (each stdout line is an event) or in a
terminal; follow the full log with `tail -f logs/usb-live.log`.

  python3 tools/op2watch.py [--port /dev/cu.usbmodemXXXX] [--quiet-secs 45]

- Owns the port (only one reader may: two readers would split the byte stream). Waits for the port to appear,
  survives the phone resetting (port gone -> "PORT GONE", back -> "PORT BACK", a new log file per boot).
- Log: logs/usb-<time>.log per boot, logs/usb-live.log -> the current one.
- Rules (RULES below): a regex, a short tag, and how often it may repeat (per tag + key) so a crash loop is one line
  a minute, not a flood. Also: no bytes for --quiet-secs while the port is open -> "SILENT" (a hang), and a summary
  line of counts every 60 s while anything fired.
"""
import argparse
import glob
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
LOGDIR = os.path.join(HERE, '..', 'logs')

# (tag, regex, key group or None, min seconds between two events with the same tag+key)
RULES = [
    ('PANIC', r'panic\(cpu|Kernel panic|software timer deadline exceeded', None, 0),
    ('CRASH', r'OP2 CRASH: (\S+?)\[\d+\] sig (\d+)', 1, 60),
    ('EXIT', r'OP2 EXIT: (\S+?)\[\d+\] rv (0x[0-9a-f]+).*reason ns (\d+) code (0x[0-9a-f]+)', 1, 30),
    ('WATCHDOG', r'0x8badf00d|watchdog.*(timeout|fired|expired)', None, 30),
    ('JETSAM', r'memorystatus.*(kill|jetsam)|jetsam.*kill', None, 30),
    ('CORPSES', r'crashed: (\S+)\. Too many corpses', 1, 120),
    ('THERMAL', r'OP2 THERM: (\d+) C >= \d+', None, 60),
    ('THERMCUT', r'thermal cutoff', None, 0),
    # not 'fault' alone: the SMMU start-up line ("RAZ/WI on fault") and default.pipelinelib matched it (2026-12-08)
    ('GPU', r'OP2 GPU(?!.*(RAZ/WI on fault|pipelinelib)).*(fence timeout|timed out|HW_FAULT=0x[1-9a-f]|GPU hang|pool.*(exhausted|full))', None, 30),
    ('DISPLAY', r'display sleep before the Home service|frozen UI|FREEZE|respring', None, 30),
    ('FPS', r'OP2 FB PERF:.* fps=([0-9.]+)', None, 60),
    ('DECODER', r'V (\S+): (create|tile session|tile ->|decodeTile|tile:|call .*(startTileSession|finalize))', 1, 0),
    ('SELFTEST', r'V SpringBoard: T  (drawn|image|thumbnail)', None, 0),
    ('ZEROSURF', r'SURF PROBE: free \S+ id \d+ \d+x\d+ (Y 0-0 nz 0|BGRA nz 0)', None, 60),
    ('ABORT', r'(abort\(\)|SIGABRT|assertion failed|Assertion failed|\*\*\* Terminating app)', None, 30),
    ('SETUP', r'DYLDINS: .*inserted into Setup|Setup\[\d+\]', None, 30),
    ('INPUT', r'NOT drained|display still asleep|no wake press|refused backboardd', None, 60),
]
COMPILED = [(t, re.compile(r), k, s) for t, r, k, s in RULES]


def emit(msg):
    sys.stdout.write(time.strftime('%H:%M:%S ') + msg + '\n')
    sys.stdout.flush()


def find_port(want):
    if want:
        return want if os.path.exists(want) else None
    c = sorted(glob.glob('/dev/cu.usbmodem*'))
    return c[0] if c else None


def open_log():
    os.makedirs(LOGDIR, exist_ok=True)
    path = os.path.join(LOGDIR, 'usb-%s.log' % time.strftime('%Y%m%d-%H%M%S'))
    live = os.path.join(LOGDIR, 'usb-live.log')
    f = open(path, 'ab', buffering=0)
    try:
        if os.path.islink(live) or os.path.exists(live):
            os.remove(live)
        os.symlink(os.path.basename(path), live)
    except OSError:
        pass
    return f, path


def check(line, last, counts):
    for tag, rx, key, gap in COMPILED:
        m = rx.search(line)
        if not m:
            continue
        if tag == 'FPS' and float(m.group(1)) >= 15:
            continue
        if tag == 'THERMAL' and int(m.group(1)) < 70:
            continue
        k = (tag, m.group(key) if key else '')
        counts[tag] = counts.get(tag, 0) + 1
        now = time.time()
        if gap and now - last.get(k, 0) < gap:
            continue
        last[k] = now
        extra = ' (x%d)' % counts[tag] if counts[tag] > 1 else ''
        emit('%s%s: %s' % (tag, extra, line.strip()[:220]))


def follow(path, quiet):
    """tail -f a log another program writes (screen's logfile), same rules"""
    emit('following %s' % path)
    f = open(path, 'rb')
    f.seek(0, 2)
    buf, last, counts, lastbyte, silent, lastsum = b'', {}, {}, time.time(), False, time.time()
    while True:
        data = f.read(65536)
        now = time.time()
        if data:
            lastbyte = now
            if silent:
                emit('SILENT ended: data again')
                silent = False
            buf += data
            while b'\n' in buf:
                ln, buf = buf.split(b'\n', 1)
                check(ln.decode('utf-8', 'replace').replace('\r', ''), last, counts)
        else:
            if not silent and now - lastbyte > quiet:
                emit('SILENT: no console output for %d s (hang, reset, or the reader stopped)' % quiet)
                silent = True
            time.sleep(0.2)
        if counts and now - lastsum > 60:
            emit('SUMMARY ' + ' '.join('%s=%d' % kv for kv in sorted(counts.items())))
            lastsum = now


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--port')
    ap.add_argument('--quiet-secs', type=int, default=45)
    ap.add_argument('--follow', help='a log file another reader writes (screen -L): tail it instead of the port')
    a = ap.parse_args()
    if a.follow:
        follow(a.follow, a.quiet_secs)
        return
    emit('waiting for the USB console port')
    while True:
        port = find_port(a.port)
        if not port:
            time.sleep(0.5)
            continue
        try:
            fd = os.open(port, os.O_RDONLY | os.O_NOCTTY | os.O_NONBLOCK)
        except OSError as e:
            emit('cannot open %s: %s (another reader, e.g. screen, holds it?)' % (port, e))
            time.sleep(5)
            continue
        os.system('stty -f %s raw -echo 115200 2>/dev/null' % port)
        log, path = open_log()
        emit('PORT OPEN %s -> %s' % (port, os.path.basename(path)))
        buf, last, counts, lastbyte, silent, lastsum = b'', {}, {}, time.time(), False, time.time()
        while True:
            try:
                data = os.read(fd, 65536)
            except BlockingIOError:
                data = None
            except OSError:
                break   # device gone (the phone reset)
            now = time.time()
            if data == b'':
                if not os.path.exists(port):
                    break
                data = None
            if data:
                log.write(data)
                lastbyte = now
                if silent:
                    emit('SILENT ended: data again')
                    silent = False
                buf += data
                while b'\n' in buf:
                    ln, buf = buf.split(b'\n', 1)
                    check(ln.decode('utf-8', 'replace'), last, counts)
            else:
                if not silent and now - lastbyte > a.quiet_secs:
                    emit('SILENT: no console output for %d s (hang?)' % a.quiet_secs)
                    silent = True
                time.sleep(0.05)
            if counts and now - lastsum > 60:
                emit('SUMMARY ' + ' '.join('%s=%d' % kv for kv in sorted(counts.items())))
                lastsum = now
        os.close(fd)
        log.close()
        emit('PORT GONE (phone reset?): log %s' % os.path.basename(path))


if __name__ == '__main__':
    main()

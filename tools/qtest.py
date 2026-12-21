#!/usr/bin/env python3
"""Run QEMU+OVMF headless, optionally send keys, take screenshots, collect serial log.
usage: qtest.py disk.img out_prefix seconds [shot@t ...] [key@t:name ...]"""
import subprocess, sys, time, socket, os
img, prefix, total = sys.argv[1], sys.argv[2], float(sys.argv[3])
events = []
for a in sys.argv[4:]:
    kind, rest = a.split('@', 1)
    if kind == 'shot': events.append((float(rest), 'shot', ''))
    elif kind == 'key':
        t, k = rest.split(':', 1); events.append((float(t), 'key', k))
events.sort()
sock = f'/tmp/{os.path.basename(prefix)}.mon'
if os.path.exists(sock): os.unlink(sock)
os.system('cp /usr/share/OVMF/OVMF_VARS_4M.fd /tmp/openvilklen_vars.fd')
log = open(prefix + '.serial', 'wb')
fw = [] if os.environ.get('QFW') == 'bios' else ['-drive', 'if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd', '-drive', 'if=pflash,format=raw,file=/tmp/openvilklen_vars.fd']
p = subprocess.Popen(['qemu-system-x86_64', '-machine', 'q35', '-m', '512', '-nodefaults', '-vga', 'std'] + fw + [
    '-drive', f'format=raw,file={img}', '-serial', 'file:' + prefix + '.serial2',
    '-display', 'none', '-monitor', f'unix:{sock},server,nowait'], stdout=log, stderr=log)
for _ in range(50):
    if os.path.exists(sock): break
    time.sleep(0.1)
s = socket.socket(socket.AF_UNIX); s.connect(sock); s.settimeout(2)
def mon(cmd):
    s.sendall((cmd + '\n').encode()); time.sleep(0.15)
    try: s.recv(65536)
    except Exception: pass
t0 = time.time(); n = 0
for t, kind, arg in events:
    while time.time() - t0 < t: time.sleep(0.05)
    if kind == 'shot':
        mon(f'screendump {prefix}_{n}.ppm'); n += 1
    else: mon(f'sendkey {arg}')
while time.time() - t0 < total and p.poll() is None: time.sleep(0.2)
if p.poll() is None: mon('quit')
try: p.wait(5)
except Exception: p.kill()
print('qemu exited' if p.returncode is not None else 'killed')

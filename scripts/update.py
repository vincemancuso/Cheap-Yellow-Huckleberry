"""Build first with .venv/bin/pio run. Upload only on the trusted home LAN."""
from pathlib import Path
import hashlib, importlib.util, os, random, socket, sys
root = Path(__file__).resolve().parents[1]
key = root / '.device/ota.key'
header = root / 'include/ota_secret.h'
if sys.argv[1:] == ['init']:
    import secrets
    os.umask(0o077)
    key.parent.mkdir(mode=0o700,exist_ok=True)
    if not key.exists():
        if header.exists(): sys.exit('Restore the original .device/ota.key first')
        with key.open('x') as f: f.write(secrets.token_hex(24))
    digest = hashlib.md5(key.read_bytes()).hexdigest()
    header.write_text('#pragma once\nconstexpr char otaDigest[] = "' + digest + '";\n')
    sys.exit()
if len(sys.argv)!=2:
    sys.exit("Specify one display hostname or private IP address")
spec = importlib.util.spec_from_file_location('espota', root/'.pio-core/packages/framework-arduinoespressif32/tools/espota.py')
ota = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ota)
ota.TIMEOUT = 5
remote = socket.gethostbyname(sys.argv[1])
import ipaddress
if not ipaddress.ip_address(remote).is_private: sys.exit('Use a private LAN address')
image = root/'.pio/build/e32r40t/firmware.bin'
if image.stat().st_size > 0x1e0000: sys.exit('Application too large')
with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:
    s.connect((remote,3232))
    local = s.getsockname()[0]
sys.exit(ota.serve(remote,local,3232,random.randint(40000,60000),key.read_text().strip(),str(image)))

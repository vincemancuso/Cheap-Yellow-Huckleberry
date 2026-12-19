"""Offline tests. Use the ArduinoJson headers installed by PlatformIO."""
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
os.chdir(root)
with tempfile.TemporaryDirectory() as tmp:
    out = Path(tmp)
    for name in ('Arduino', 'ESPmDNS', 'Preferences', 'PubSubClient', 'TFT_eSPI',
                 'WiFi', 'WiFiManager', 'display_ota', 'ArduinoOTA', 'esp_ota_ops', 'esp_timer', 'ota_secret'):
        (out / (name + '.h')).touch()
    (out / 'secrets.h').write_bytes(Path('include/secrets.example.h').read_bytes())
    (out / 'real_ota.h').write_bytes(Path('include/display_ota.h').read_bytes())
    flags = ['-fsanitize=address,undefined', '-fno-sanitize-recover=all'] if os.getenv('SANITIZE') else []
    for name in ('feeding', 'artwork', 'ota', 'display'):
        exe = out / name
        subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++17', *flags, '-I'+tmp, '-Iinclude',
                        '-I.pio/libdeps/e32r40t/ArduinoJson/src', 'tests/'+name+'.cpp',
                        '-o', exe], check=True)
        data = subprocess.check_output([exe])
        if name == 'artwork':
            if hashlib.sha256(data).hexdigest() != Path('tests/artwork.sha256').read_text().strip():
                raise SystemExit('Decoded artwork differs from v2.1')
        print(name, 'passed')
    size = 320 * 480 * 2
    frames = Path('tests/night.sha256').read_text().splitlines()
    assert len(data) == len(frames) * size
    for i, row in enumerate(frames):
        expected, screen = row.split()
        actual = hashlib.sha256(data[i*size:(i+1)*size]).hexdigest()
        if actual != expected:
            raise SystemExit(f'{screen} pixels changed: {actual}')
    print(f'{len(frames)} RGB565 frames match v2.1')

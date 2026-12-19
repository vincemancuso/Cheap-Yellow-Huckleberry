"""Compare an ESP32 build with the original v2.1 image, in bytes."""
import json
from pathlib import Path
import struct
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
build = Path(sys.argv[1]) if len(sys.argv)>1 else root / '.pio/build/e32r40t'
tools = root / '.pio-core/packages/toolchain-xtensa-esp32/bin'
elf = build / 'firmware.elf'

def read_tool(name, *flags):
    tool = tools / ('xtensa-esp32-elf-' + name)
    return subprocess.check_output([tool, *flags, elf], text=True).splitlines()

table = (build / 'partitions.bin').read_bytes()
slots = {}
for offset in range(0, len(table), 32):
    magic, kind, subtype, address, size = struct.unpack_from('<HBBII', table, offset)
    if magic == 0x50AA and kind == 0 and subtype in (16,17):
        slots[subtype] = (address, size)
if slots != {16:(0x10000,0x1e0000),17:(0x1f0000,0x1e0000)}:
    sys.exit('Unexpected OTA layout. Check partition offsets and capacities.')
sections = {s[0]:int(s[1]) for line in read_tool('size','-A')
            if (s:=line.split()) and s[0] in ('.dram0.data','.dram0.bss')}
art = sum(int(line.split()[1]) for line in read_tool('nm','-S','-C','-t','d')
          if ' Art::' in line)
image = (build / 'firmware.bin').stat().st_size
metrics = dict(image=image, free=slots[16][1]-image,
               static_ram=sections['.dram0.data']+sections['.dram0.bss'], artwork=art)
reference = json.loads((root / 'tests/v2.1-size.json').read_text())
print(f'{"Bytes":12} {"v2.1":>12} {"Current":>12} {"Change":>12}')
for key,value in metrics.items():
    before = reference[key]
    print(f'{key:12} {before:12,} {value:12,} {value-before:+12,}')
if image<=0 or metrics['free']<0:
    sys.exit('Invalid image size for OTA')

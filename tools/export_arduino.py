"""Export the same firmware to a ready-to-open Arduino IDE sketch."""
from pathlib import Path
import sys
root = Path(__file__).resolve().parents[1]
files = {
    'RfidLending.ino': '// ESP32 RFID lending box: phone display over Wi-Fi.\n// Firmware is in the Firmware.cpp tab; change settings in Config.h.\n// Open this sketch folder intact and select NodeMCU-32S.\n',
    'Firmware.cpp': (root / 'src/main.cpp').read_text(),
    **{name: (root / 'include' / name).read_text() for name in ['Config.h', 'Model.h', 'WebPage.h']},
}
output = root / 'arduino/RfidLending'
check = '--check' in sys.argv
for name, content in files.items():
    target = output / name
    if check:
        if not target.exists() or target.read_text() != content:
            raise SystemExit(f'Sketch out of date: {name}; run python tools/export_arduino.py')
    else:
        output.mkdir(parents=True, exist_ok=True)
        target.write_text(content)
print('Arduino sketch is up to date' if check else 'Arduino sketch exported')

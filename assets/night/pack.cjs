// PackBits variant. A control byte below 128 starts 1–128 literal bytes.
// Otherwise it repeats the following byte 3–130 times. Pack glyphs separately.
function pack(bytes) {
  const out = [];
  let literal = 0;
  function flush(end) {
    while (literal < end) {
      const count = Math.min(128, end - literal);
      out.push(count - 1, ...bytes.slice(literal, literal + count));
      literal += count;
    }
  }
  for (let i = 0; i < bytes.length;) {
    let end = i + 1;
    while (end < bytes.length && end - i < 130 && bytes[end] === bytes[i]) ++end;
    if (end - i >= 3) {
      flush(i);
      out.push(128 + end - i - 3, bytes[i]);
      literal = end;
    }
    i = end;
  }
  flush(bytes.length);
  return out;
}

function font(emit, size, widths, alpha) {
  const positions = [], packed = [];
  let start = 0;
  for (const width of widths) {
    const end = start + width * (size + 10);
    positions.push(packed.length);
    packed.push(...pack(alpha.slice(start, end)));
    start = end;
  }
  if (widths.length !== 95 || start !== alpha.length || packed.length > 65535)
    throw Error('Invalid glyph layout for size ' + size);
  emit('uint16_t', 'pos' + size, positions);
  emit('uint8_t', 'width' + size, widths);
  emit('uint8_t', 'alpha' + size, packed);
}

function headerFor(data) {
  let header = '#pragma once\nnamespace Art {\n';
  function emit(type,name,bytes) {
    header += 'static const '+type+' '+name+'[] PROGMEM = {\n';
    for(let i=0;i<bytes.length;i+=64) header+=bytes.slice(i,i+64).join(',')+',\n';
    header += '};\n';
  }
  for(const [name,height] of Object.entries({diaper:480,feed:480,sleep:480,nursing:206,
      timerControls:151,priority:54,back:47,cream:47})) {
    if(data[name]?.length !== 320*height) throw Error('Expected uncompressed '+name);
    const palette = data[name+'Pal'];
    if (palette.length > 256 || data[name].some(id => id >= palette.length))
      throw Error('Invalid palette for '+name);
    emit('uint16_t', name+'Pal', palette);
    emit('uint8_t', name, pack(data[name]));
  }
  for(const size of [15,20,34]) font(emit,size,data['width'+size],data['alpha'+size]);
  return header+'}\n';
}

module.exports = {headerFor};

// Repack a reviewed, uncompressed header without rasterizing the artwork again.
if (require.main === module) {
  const source = require('node:fs').readFileSync(0,'utf8');
  const data = {};
  for (const [,name,values] of source.matchAll(/uint\d+_t (\w+)\[\] PROGMEM = \{([^}]+)\}/g))
    data[name] = values.match(/\d+/g).map(Number);
  process.stdout.write(headerFor(data));
}

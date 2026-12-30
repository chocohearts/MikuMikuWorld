// WebCodecs MP4 export for the web build: H.264 video through VideoEncoder plus a small ISO BMFF (MP4) muxer.
// Video only: the web build has no audio decoding, so exported files have no audio track.
(function () {
  'use strict';

  var STATE_INIT = 0;
  var STATE_RUNNING = 1;
  var STATE_FINISHING = 2;
  var STATE_DONE = 3;
  var STATE_FAILED = 4;
  var STATE_CANCELLED = 5;

  // ---- MP4 box helpers ----
  function u8(v) { return v & 255; }
  function be16(v) { return [u8(v >> 8), u8(v)]; }
  function be32(v) { return [u8(v >>> 24), u8(v >>> 16), u8(v >>> 8), u8(v)]; }
  function ascii(s) {
    var out = new Uint8Array(s.length);
    for (var i = 0; i < s.length; i++) out[i] = s.charCodeAt(i) & 255;
    return out;
  }
  function toBytes(part) { return part instanceof Uint8Array ? part : new Uint8Array(part); }
  function concat(parts) {
    var length = 0, i;
    for (i = 0; i < parts.length; i++) length += parts[i].length;
    var out = new Uint8Array(length);
    var offset = 0;
    for (i = 0; i < parts.length; i++) { out.set(parts[i], offset); offset += parts[i].length; }
    return out;
  }
  function box(type) {
    var parts = [];
    for (var i = 1; i < arguments.length; i++) parts.push(toBytes(arguments[i]));
    var out = concat(parts);
    var header = new Uint8Array(8);
    header.set(be32(out.length + 8), 0);
    header.set(ascii(type), 4);
    return concat([header, out]);
  }
  function fullBox(type, version, flags) {
    var vf = [u8(version), u8(flags >>> 16), u8(flags >>> 8), u8(flags)];
    var parts = [vf];
    for (var i = 3; i < arguments.length; i++) parts.push(toBytes(arguments[i]));
    return box.apply(null, [type, concat(parts)]);
  }

  var UNITY_MATRIX = concat([
    be32(0x00010000), be32(0), be32(0),
    be32(0), be32(0x00010000), be32(0),
    be32(0), be32(0), be32(0x40000000),
  ]);

  function buildMp4(samples, avcC, keyFrames, width, height, fps) {
    var n = samples.length;
    var sizes = [];
    var total = 0;
    for (var i = 0; i < n; i++) { sizes.push(samples[i].length); total += samples[i].length; }

    var durationMs = Math.round(n * 1000 / fps);
    var mvhd = fullBox('mvhd', 0, 0,
      be32(0), be32(0), be32(1000), be32(durationMs),
      be32(0x00010000), be16(0x0100), new Uint8Array(10),
      UNITY_MATRIX, new Uint8Array(24), be32(2));
    var tkhd = fullBox('tkhd', 0, 3,
      be32(0), be32(0), be32(1), be32(0), be32(durationMs), new Uint8Array(8),
      be16(0), be16(0), be16(0), be16(0),
      UNITY_MATRIX, be32(width << 16), be32(height << 16));
    var mdhd = fullBox('mdhd', 0, 0, be32(0), be32(0), be32(fps), be32(n), be16(0x55c4), be16(0));
    var hdlr = fullBox('hdlr', 0, 0, be32(0), ascii('vide'), new Uint8Array(12), ascii('VideoHandler\0'));
    var avc1 = box('avc1',
      new Uint8Array(6), be16(1),
      be16(0), be16(0), new Uint8Array(12),
      be16(width), be16(height),
      be32(0x00480000), be32(0x00480000),
      be32(0),
      be16(1),
      new Uint8Array(32),
      be16(0x0018), be16(0xffff),
      avcC);
    var stsd = fullBox('stsd', 0, 0, be32(1), avc1);
    var stts = fullBox('stts', 0, 0, be32(1), be32(n), be32(1));
    var stssParts = [be32(keyFrames.length)];
    for (var k = 0; k < keyFrames.length; k++) stssParts.push(be32(keyFrames[k]));
    var stss = fullBox.apply(null, ['stss', 0, 0].concat(stssParts));
    var stsc = fullBox('stsc', 0, 0, be32(1), be32(1), be32(n), be32(1));
    var stszParts = [be32(0), be32(n)];
    for (var s = 0; s < n; s++) stszParts.push(be32(sizes[s]));
    var stsz = fullBox.apply(null, ['stsz', 0, 0].concat(stszParts));

    function makeMoov(chunkOffset) {
      var stco = fullBox('stco', 0, 0, be32(1), be32(chunkOffset));
      var stbl = box('stbl', stsd, stts, stss, stsc, stsz, stco);
      var dinf = box('dinf', fullBox('dref', 0, 0, be32(1), fullBox('url ', 0, 1)));
      var vmhd = fullBox('vmhd', 0, 1, be16(0), be16(0), be16(0), be16(0));
      var minf = box('minf', vmhd, dinf, stbl);
      var mdia = box('mdia', mdhd, hdlr, minf);
      var trak = box('trak', tkhd, mdia);
      return box('moov', mvhd, trak);
    }

    var ftyp = box('ftyp', ascii('isom'), be32(512), ascii('isom'), ascii('iso2'), ascii('avc1'), ascii('mp41'));
    var moov = makeMoov(0);
    var dataOffset = ftyp.length + moov.length + 8;
    moov = makeMoov(dataOffset);

    var mdat = new Uint8Array(8 + total);
    mdat.set(be32(8 + total), 0);
    mdat.set(ascii('mdat'), 4);

    var out = new Uint8Array(ftyp.length + moov.length + mdat.length);
    out.set(ftyp, 0);
    out.set(moov, ftyp.length);
    out.set(mdat, ftyp.length + moov.length);
    var pos = ftyp.length + moov.length + 8;
    for (var j = 0; j < n; j++) { out.set(samples[j], pos); pos += samples[j].length; }
    return out;
  }

  // H.264 High profile levels: [level hex, max frame size in macroblocks, max macroblocks per second].
  function pickCodecs(w, h, fps) {
    var frameMbs = Math.ceil(w / 16) * Math.ceil(h / 16);
    var mbsPerSec = frameMbs * fps;
    var levels = [
      ['28', 8192, 245760],
      ['2a', 8704, 522240],
      ['32', 22080, 589824],
      ['33', 36864, 983040],
      ['34', 36864, 2073600],
    ];
    var best = '34';
    for (var i = 0; i < levels.length; i++) {
      if (frameMbs <= levels[i][1] && mbsPerSec <= levels[i][2]) { best = levels[i][0]; break; }
    }
    var list = [];
    function add(profile, level) {
      var codec = 'avc1.' + profile + level;
      if (list.indexOf(codec) === -1) list.push(codec);
    }
    // Browsers often accept only some profile/level pairs (for example High at level 4.0 but
    // not 4.2), so try the computed level first and then the common ones for every profile.
    // Codec strings are avc1.PPCCLL: profile, constraint flags, level.
    var profiles = ['6400', '4d00', '4200'];
    add(profiles[0], best);
    var levels = [best, '34', '2a', '28', '1f', '1e', '32', '33'];
    for (var p = 0; p < profiles.length; p++)
      for (var l = 0; l < levels.length; l++) add(profiles[p], levels[l]);
    return list;
  }

  function downloadMp4(bytes, filename) {
    var name = String(filename || 'preview.mp4');
    name = name.substring(Math.max(name.lastIndexOf('/'), name.lastIndexOf('\\')) + 1) || 'preview.mp4';
    if (!/\.mp4$/i.test(name)) name += '.mp4';
    var blob = new Blob([bytes], { type: 'video/mp4' });
    var url = URL.createObjectURL(blob);
    var a = document.createElement('a');
    a.href = url;
    a.download = name;
    a.style.display = 'none';
    document.body.appendChild(a);
    a.click();
    window.setTimeout(function () {
      URL.revokeObjectURL(url);
      if (a.parentNode) a.parentNode.removeChild(a);
    }, 60000);
  }

  var W = {
    state: STATE_FAILED,
    error: '',
    encoded: 0,
    totalFrames: 0,
    width: 0,
    height: 0,
    fps: 30,
    quality: 16,
    filename: 'preview.mp4',
    encoder: null,
    chunks: [],
    avcC: null,
    keyInterval: 60,
    lastSize: 0,
  };

  function fail(err) {
    if (W.state === STATE_CANCELLED) return;
    W.state = STATE_FAILED;
    W.error = String(err && err.message ? err.message : err);
    try {
      if (W.encoder && W.encoder.state !== 'closed') W.encoder.close();
    } catch (e) {}
  }

  function start(filename, width, height, fps, duration, quality) {
    W.filename = filename || 'preview.mp4';
    W.width = width | 0;
    W.height = height | 0;
    W.fps = Math.max(1, fps | 0);
    W.quality = Math.max(0, Math.min(51, quality | 0));
    W.totalFrames = Math.max(1, Math.ceil(duration * W.fps - 1e-9));
    W.encoded = 0;
    W.chunks = [];
    W.avcC = null;
    W.error = '';
    W.lastSize = 0;
    W.encoder = null;
    W.state = STATE_INIT;

    if (typeof VideoEncoder === 'undefined') {
      W.state = STATE_FAILED;
      W.error = 'VideoEncoder is not available in this browser.';
      return;
    }

    W.keyInterval = Math.max(1, Math.round(W.fps * 2));
    var w = W.width, h = W.height, frameRate = W.fps;
    // Quality 0..51 (lower is better), like the FFmpeg exporter option.
    var bitsPerPixel = Math.min(0.3, Math.max(0.012, 0.25 * Math.pow(0.92, W.quality)));
    var bitrate = Math.max(100000, Math.round(w * h * frameRate * bitsPerPixel));
    var candidates = pickCodecs(w, h, frameRate);

    (async function () {
      try {
        var chosen = null;
        for (var i = 0; i < candidates.length; i++) {
          var cfg = { codec: candidates[i], width: w, height: h, bitrate: bitrate, framerate: frameRate, avc: { format: 'avc' } };
          var support = null;
          try { support = await VideoEncoder.isConfigSupported(cfg); } catch (err) { support = null; }
          if (support && support.supported) { chosen = cfg; break; }
        }
        if (!chosen) throw new Error('No supported H.264 encoder configuration for ' + w + 'x' + h + ' at ' + frameRate + ' fps.');
        if (W.state !== STATE_INIT) return;

        var encoder = new VideoEncoder({
          output: function (chunk, metadata) {
            if (W.state !== STATE_RUNNING && W.state !== STATE_FINISHING) return;
            try {
              if (!W.avcC && metadata && metadata.decoderConfig && metadata.decoderConfig.description) {
                var d = metadata.decoderConfig.description;
                W.avcC = d instanceof ArrayBuffer
                  ? new Uint8Array(d.slice(0))
                  : new Uint8Array(d.buffer.slice(d.byteOffset, d.byteOffset + d.byteLength));
              }
              var data = new Uint8Array(chunk.byteLength);
              chunk.copyTo(data);
              W.chunks.push({ data: data, key: chunk.type === 'key' });
              W.encoded = W.chunks.length;
            } catch (err) {
              fail(err);
            }
          },
          error: function (err) { fail(err); },
        });
        W.encoder = encoder;
        encoder.configure(chosen);
        W.state = STATE_RUNNING;
      } catch (err) {
        fail(err);
      }
    })();
  }

  function canAccept() {
    return W.state === STATE_RUNNING && !!W.encoder && W.encoder.encodeQueueSize < 4;
  }

  // ptr: RGBA pixels from glReadPixels (bottom row first), copied into a top-down RGBX video frame.
  function submit(ptr, size, frameIndex) {
    if (W.state !== STATE_RUNNING || !W.encoder) return 0;
    try {
      var w = W.width, h = W.height, stride = w * 4;
      if (size !== stride * h) throw new Error('Unexpected frame size: ' + size + ' (expected ' + (stride * h) + ').');
      var heap = Module.HEAPU8;
      var src = heap.subarray(ptr, ptr + size);
      var flipped = new Uint8Array(size);
      for (var y = 0; y < h; y++) flipped.set(src.subarray((h - 1 - y) * stride, (h - y) * stride), y * stride);
      var frame = new VideoFrame(flipped, {
        format: 'RGBX',
        codedWidth: w,
        codedHeight: h,
        timestamp: Math.round(frameIndex * 1000000 / W.fps),
        duration: Math.round(1000000 / W.fps),
      });
      try {
        W.encoder.encode(frame, { keyFrame: (frameIndex % W.keyInterval) === 0 });
      } finally {
        frame.close();
      }
      return 1;
    } catch (err) {
      fail(err);
      return 0;
    }
  }

  async function finish() {
    if (W.state === STATE_DONE || W.state === STATE_FAILED || W.state === STATE_CANCELLED) return;
    try {
      // start() checks codec support asynchronously.
      while (W.state === STATE_INIT) await new Promise(function (resolve) { setTimeout(resolve, 5); });
      if (W.state !== STATE_RUNNING) return;
      W.state = STATE_FINISHING;
      await W.encoder.flush();
      if (W.state !== STATE_FINISHING) return;
      if (!W.avcC) throw new Error('The encoder did not provide an AVC decoder configuration.');
      if (W.chunks.length === 0) throw new Error('The encoder did not produce any video frames.');

      var samples = [];
      var keys = [];
      for (var i = 0; i < W.chunks.length; i++) {
        samples.push(W.chunks[i].data);
        if (W.chunks[i].key) keys.push(i + 1);
      }
      var mp4 = buildMp4(samples, box('avcC', W.avcC), keys, W.width, W.height, W.fps);
      W.lastSize = mp4.length;
      downloadMp4(mp4, W.filename);
      W.chunks = [];
      try { W.encoder.close(); } catch (e) {}
      W.state = STATE_DONE;
    } catch (err) {
      if (W.state === STATE_CANCELLED || W.state === STATE_FAILED) return;
      fail(err);
    }
  }

  function cancel() {
    if (W.state === STATE_DONE || W.state === STATE_FAILED || W.state === STATE_CANCELLED) return;
    W.state = STATE_CANCELLED;
    W.chunks = [];
    try {
      if (W.encoder && W.encoder.state !== 'closed') W.encoder.close();
    } catch (e) {}
  }

  window.MMWWebCodecs = {
    start: start,
    canAccept: canAccept,
    submit: submit,
    finish: finish,
    cancel: cancel,
    get state() { return W.state; },
    get error() { return W.error; },
    get encoded() { return W.encoded; },
    get totalFrames() { return W.totalFrames; },
    get lastSize() { return W.lastSize; },
  };
})();

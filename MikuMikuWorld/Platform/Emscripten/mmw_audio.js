// Web Audio backend for the Emscripten build. Used by MikuMikuWorld/Audio/WebAudioStub.cpp.
// Music: decodeAudioData + AudioBufferSourceNode. Sound effects: preloaded from /res/sound.
(function () {
  'use strict';

  var A = {
    ctx: null,
    music: null,
    state: 'none', // 'none' | 'loading' | 'ready' | 'error'
    loadSeq: 0,
    musicGain: null,
    seGain: null,
    source: null,
    playing: false,
    atEnd: false,
    startCtxTime: 0,
    startOffset: 0,
    startSpeed: 1,
    offset: 0, // music offset in seconds
    speed: 1,
    masterVolume: 1,
    musicVolume: 1,
    seVolume: 1,
    scoreSeVolume: 1,
    sePaths: {},   // key -> file in the virtual file system
    seBuffers: {}, // key -> AudioBuffer
    seLoading: {}, // key -> true while decoding
    seActive: [],  // { src, gain, when, hold, absEnd }
    seHold: {}     // key -> active hold entry
  };

  function ensureCtx() {
    if (!A.ctx) {
      var AC = window.AudioContext || window.webkitAudioContext;
      if (!AC) return null;
      try { A.ctx = new AC(); } catch (e) { return null; }
      A.musicGain = A.ctx.createGain();
      A.musicGain.connect(A.ctx.destination);
      A.seGain = A.ctx.createGain();
      A.seGain.connect(A.ctx.destination);
      applyVolumes();
    }
    return A.ctx;
  }

  function resumeCtx() {
    if (A.ctx && A.ctx.state === 'suspended') A.ctx.resume().catch(function () {});
  }

  function applyVolumes() {
    if (!A.ctx) return;
    A.musicGain.gain.value = A.masterVolume * A.musicVolume;
    A.seGain.gain.value = A.masterVolume * A.seVolume * A.scoreSeVolume;
  }

  function startDecodeSe(key) {
    if (A.seBuffers[key] || A.seLoading[key] || !A.ctx || !A.sePaths[key]) return;
    var data;
    try { data = FS.readFile(A.sePaths[key]); } catch (e) { return; }
    A.seLoading[key] = true;
    var copy = new Uint8Array(data.length);
    copy.set(data);
    A.ctx.decodeAudioData(copy.buffer).then(function (buffer) {
      A.seBuffers[key] = buffer;
      A.seLoading[key] = false;
    }, function () { A.seLoading[key] = false; });
  }

  // Browsers keep a new AudioContext suspended until a user gesture, so the context and the
  // sound effect decodes wait for the first pointer or key input.
  function unlock() {
    if (!A.ctx) {
      if (!ensureCtx()) return;
      for (var key in A.sePaths) startDecodeSe(key);
    }
    resumeCtx();
  }
  window.addEventListener('pointerdown', unlock, true);
  window.addEventListener('keydown', unlock, true);
  window.addEventListener('touchstart', unlock, true);

  // ----- Music -----

  function clampPos(p) {
    if (!A.music) return 0;
    return Math.max(0, Math.min(A.music.duration, p));
  }

  function stopSource() {
    if (A.source) {
      var src = A.source;
      A.source = null;
      src.onended = null;
      try { src.stop(); } catch (e) {}
      try { src.disconnect(); } catch (e) {}
    }
    A.playing = false;
  }

  function startSource(when, offset) {
    stopSource();
    if (!A.ctx || !A.music) return;
    var src = A.ctx.createBufferSource();
    src.buffer = A.music;
    src.playbackRate.value = A.speed;
    src.connect(A.musicGain);
    src.onended = function () {
      if (A.source === src) {
        A.source = null;
        A.playing = false;
        A.atEnd = true;
        A.startOffset = A.music ? A.music.duration : 0;
      }
    };
    A.source = src;
    A.playing = true;
    A.atEnd = false;
    A.startCtxTime = when;
    A.startOffset = offset;
    A.startSpeed = A.speed;
    try { src.start(when, offset); } catch (e) { A.playing = false; A.source = null; }
  }

  // ----- Sound effects -----

  function trackSe(entry) {
    A.seActive.push(entry);
    entry.src.onended = function () {
      var i = A.seActive.indexOf(entry);
      if (i >= 0) A.seActive.splice(i, 1);
      if (entry.hold && A.seHold[entry.key] === entry) A.seHold[entry.key] = null;
      try { entry.gain.disconnect(); } catch (e) {}
    };
  }

  var MMWAudio = {
    loadMusic: function (bytes, name) {
      var ctx = ensureCtx();
      stopSource();
      A.music = null;
      A.atEnd = false;
      A.startOffset = 0;
      var seq = ++A.loadSeq;
      if (!ctx) { A.state = 'error'; return; }
      A.state = 'loading';
      // decodeAudioData detaches the input buffer, so pass a private copy.
      var copy = new Uint8Array(bytes.length);
      copy.set(bytes);
      ctx.decodeAudioData(copy.buffer).then(function (buffer) {
        if (seq !== A.loadSeq) return;
        A.music = buffer;
        A.state = 'ready';
      }, function () {
        if (seq === A.loadSeq) A.state = 'error';
      });
    },

    isMusicReady: function () { return A.state === 'ready' && !!A.music; },
    getLength: function () { return A.music ? A.music.duration : 0; },

    play: function (currentTime, offset, speed) {
      var ctx = ensureCtx();
      if (!ctx || !A.music) return;
      resumeCtx();
      A.offset = offset;
      A.speed = speed;
      var pos = currentTime - offset;
      if (pos >= A.music.duration) { stopSource(); A.atEnd = true; return; }
      if (pos < 0) startSource(ctx.currentTime + (-pos) / speed, 0);
      else startSource(ctx.currentTime, pos);
    },

    stop: function () { stopSource(); },

    seek: function (time, offset) {
      A.offset = offset;
      if (!A.music) return;
      var pos = time - offset;
      if (A.playing) startSource(A.ctx.currentTime, clampPos(pos));
      else { A.startOffset = clampPos(pos); A.atEnd = pos >= A.music.duration; }
    },

    setOffset: function (currentTime, offset, speed) {
      A.offset = offset;
      A.speed = speed;
      if (!A.music) return;
      var pos = currentTime - offset;
      if (A.playing) {
        if (pos >= A.music.duration) { stopSource(); A.atEnd = true; }
        else startSource(A.ctx.currentTime + Math.max(0, -pos) / speed, Math.max(0, pos));
      } else {
        A.startOffset = clampPos(pos);
      }
    },

    getPosition: function () {
      if (!A.music) return 0;
      if (A.playing && A.ctx)
        return clampPos(A.startOffset + Math.max(0, A.ctx.currentTime - A.startCtxTime) * A.startSpeed);
      return clampPos(A.startOffset);
    },

    isAtEnd: function () {
      if (!A.music) return false;
      if (A.playing && A.ctx) {
        var pos = A.startOffset + Math.max(0, A.ctx.currentTime - A.startCtxTime) * A.startSpeed;
        if (pos >= A.music.duration) return true;
      }
      return A.atEnd;
    },

    dispose: function () {
      stopSource();
      A.music = null;
      A.state = 'none';
      A.atEnd = false;
      A.startOffset = 0;
      A.loadSeq++;
    },

    setSpeed: function (speed) { A.speed = speed; },

    setVolumes: function (master, musicVol, seVol, scoreSeVol) {
      A.masterVolume = master;
      A.musicVolume = musicVol;
      A.seVolume = seVol;
      A.scoreSeVolume = scoreSeVol;
      applyVolumes();
    },

    setScoreSeVolume: function (volume) {
      A.scoreSeVolume = volume;
      applyVolumes();
    },

    loadSE: function (key, path) {
      A.sePaths[key] = path;
      if (A.ctx) startDecodeSe(key);
    },

    // absStart/absEnd are chart times in seconds (absEnd < 0 means no end).
    playSE: function (key, absStart, absEnd, currentTime, speed, hold, baseVolume) {
      var ctx = ensureCtx();
      var buf = A.seBuffers[key];
      if (!ctx || !buf) return;
      var now = ctx.currentTime;
      var when = now + Math.max(0, (absStart - currentTime) / speed);

      if (hold) {
        var h = A.seHold[key];
        if (h && absEnd >= 0 && absStart <= h.absEnd + 0.02 && absEnd > h.absEnd) {
          // Extend the running hold sound.
          h.absEnd = absEnd;
          try { h.src.stop(when + Math.max(0, absEnd - Math.max(absStart, currentTime)) / speed); } catch (e) {}
          return;
        }
        if (h) { try { h.src.stop(); } catch (e) {} }
        var src = ctx.createBufferSource();
        src.buffer = buf;
        src.loop = true;
        src.loopStart = Math.min(3000 / buf.sampleRate, buf.duration / 2);
        src.loopEnd = Math.max(src.loopStart + 0.01, buf.duration - 3000 / buf.sampleRate);
        var gain = ctx.createGain();
        gain.gain.value = baseVolume;
        src.connect(gain);
        gain.connect(A.seGain);
        src.start(when, 0);
        if (absEnd >= 0) src.stop(when + Math.max(0, (absEnd - absStart) / speed));
        var entry = { src: src, gain: gain, when: when, hold: true, absEnd: absEnd, key: key };
        A.seHold[key] = entry;
        trackSe(entry);
        return;
      }

      var one = ctx.createBufferSource();
      one.buffer = buf;
      var oneGain = ctx.createGain();
      oneGain.gain.value = baseVolume;
      one.connect(oneGain);
      oneGain.connect(A.seGain);
      one.start(when);
      if (absEnd > absStart) one.stop(when + (absEnd - absStart) / speed);
      trackSe({ src: one, gain: oneGain, when: when, hold: false, absEnd: absEnd, key: key });
    },

    stopSE: function (all) {
      var now = A.ctx ? A.ctx.currentTime : 0;
      for (var i = A.seActive.length - 1; i >= 0; i--) {
        var e = A.seActive[i];
        if (all || e.hold || e.when > now) {
          try { e.src.stop(); } catch (err) {}
        }
      }
      if (all) A.seHold = {};
    },

    // Read-only state for debugging and tests.
    get contextState() { return A.ctx ? A.ctx.state : 'none'; },
    get playing() { return A.playing; },
    get seCount() { var n = 0; for (var key in A.seBuffers) n++; return n; }
  };

  window.MMWAudio = MMWAudio;
})();

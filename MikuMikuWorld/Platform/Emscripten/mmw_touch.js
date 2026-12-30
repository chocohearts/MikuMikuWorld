// Touch gestures for the web build.
// Touches outside the notes timeline go to GLFW as mouse input (one finger = left mouse button).
// Touches on the notes timeline go to C++ (ScoreEditorTimeline::updateTouch):
//   tap = place or select a note, double tap = delete a note, drag = pan or move a selected note,
//   long press + drag = place a hold note. Two fingers pan and pinch zoom in the timeline,
//   and scroll other panels through mouse wheel input.
(function () {
  'use strict';

  var active = new Map(); // touch identifier -> {x, y} in canvas pixels
  var mode = 'none';      // 'none' | 'timeline' | 'ui'
  var primaryId = -1;     // touch identifier GLFW uses as the mouse pointer
  var multi = false;      // two or more fingers are down

  function canvas() { return document.getElementById('canvas'); }

  function localPoint(t) {
    var r = canvas().getBoundingClientRect();
    return { x: t.clientX - r.left, y: t.clientY - r.top };
  }

  function block(e) {
    e.preventDefault();
    e.stopPropagation();
    e.stopImmediatePropagation();
  }

  // type: 0 = start, 1 = move, 2 = end, 3 = cancel. area: 1 = timeline, 0 = other UI.
  // ts is the event creation time (e.timeStamp), so tap timing does not depend on frame rate.
  function send(type, id, p, area, ts) {
    if (typeof Module === 'undefined' || typeof Module._mmw_touch_event !== 'function') return;
    try {
      Module._mmw_touch_event(type, id, p.x, p.y, area, ts > 0 ? ts : performance.now());
    } catch (e) {
      console.error('touch event failed: ' + e);
    }
  }

  function hitTest(p) {
    if (typeof Module === 'undefined' || typeof Module._mmw_touch_hit !== 'function') return 0;
    try {
      return Module._mmw_touch_hit(p.x, p.y) | 0;
    } catch (e) {
      return 0;
    }
  }

  function synthMouse(type, x, y) {
    var c = canvas();
    if (!c) return;
    c.dispatchEvent(new MouseEvent(type, {
      bubbles: true,
      cancelable: true,
      view: window,
      clientX: x,
      clientY: y,
      button: 0,
      buttons: type === 'mouseup' ? 0 : 1,
    }));
  }

  function centroid() {
    var x = 0, y = 0;
    active.forEach(function (p) { x += p.x; y += p.y; });
    var n = active.size || 1;
    return { x: x / n, y: y / n };
  }

  function reset() {
    if (mode !== 'none' && active.size > 0) {
      var area = mode === 'timeline' ? 1 : 0;
      active.forEach(function (p, id) { send(3, id, p, area); });
    }
    active.clear();
    mode = 'none';
    primaryId = -1;
    multi = false;
  }

  function onTouchStart(e) {
    var ts = e.timeStamp;
    for (var i = 0; i < e.changedTouches.length; i++) {
      var t = e.changedTouches[i];
      var p = localPoint(t);
      active.set(t.identifier, p);
      if (active.size === 1) {
        // hit: 0 = outside the timeline, 1 = timeline grid, 2 = on a note.
        if (hitTest(p) !== 0) {
          mode = 'timeline';
          primaryId = t.identifier;
          block(e);
          send(0, t.identifier, p, 1, ts);
        } else {
          mode = 'ui';
          primaryId = t.identifier;
          // Not blocked: Emscripten GLFW turns this touch into mouse movement and a left button press.
          // C++ still tracks the finger so a second finger can scroll with two fingers.
          send(0, t.identifier, p, 0, ts);
        }
      } else if (mode === 'timeline') {
        block(e);
        send(0, t.identifier, p, 1, ts);
      } else if (mode === 'ui') {
        block(e);
        send(0, t.identifier, p, 0, ts);
        if (!multi) {
          multi = true;
          var primary = active.get(primaryId) || p;
          // Release the mouse button GLFW pressed for the first finger. The two fingers now scroll.
          synthMouse('mouseup', primary.x, primary.y);
        }
      }
    }
  }

  function onTouchMove(e) {
    var ts = e.timeStamp;
    for (var i = 0; i < e.changedTouches.length; i++) {
      var t = e.changedTouches[i];
      var p = localPoint(t);
      active.set(t.identifier, p);
      if (mode === 'timeline') {
        block(e);
        send(1, t.identifier, p, 1, ts);
      } else if (mode === 'ui') {
        if (!multi && t.identifier === primaryId) {
          // One finger on the UI: GLFW handles it as mouse drag (sliders, text selection, buttons).
          continue;
        }
        block(e);
        send(1, t.identifier, p, 0, ts);
      }
    }
    if (mode === 'ui' && multi) {
      var c = centroid();
      synthMouse('mousemove', c.x, c.y);
    }
  }

  function onTouchEnd(e) {
    if (mode === 'none') {
      reset();
      return;
    }

    var ts = e.timeStamp;
    var area = mode === 'timeline' ? 1 : 0;
    var containsPrimary = false;
    var ended = [];
    for (var i = 0; i < e.changedTouches.length; i++) {
      var t = e.changedTouches[i];
      var p = localPoint(t);
      if (t.identifier === primaryId) containsPrimary = true;
      ended.push({ id: t.identifier, p: p });
      active.delete(t.identifier);
    }
    for (var j = 0; j < ended.length; j++)
      send(2, ended[j].id, ended[j].p, area, ts);

    if (mode === 'timeline') {
      block(e);
    } else if (!containsPrimary) {
      // GLFW keeps the identifier of its primary touch. Let the primary touch end reach it so it can clear it.
      block(e);
    }

    if (active.size === 0) {
      mode = 'none';
      primaryId = -1;
      multi = false;
    }
  }

  window.addEventListener('touchstart', onTouchStart, { capture: true, passive: false });
  window.addEventListener('touchmove', onTouchMove, { capture: true, passive: false });
  window.addEventListener('touchend', onTouchEnd, { capture: true, passive: false });
  window.addEventListener('touchcancel', onTouchEnd, { capture: true, passive: false });
  window.addEventListener('blur', reset);
})();

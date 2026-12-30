// Browser input shim for the web build.
// On the desktop the window gets keyboard shortcuts and mouse gestures directly from GLFW and ImGui.
// In a browser the page must claim these inputs, or the browser acts on them itself
// (Ctrl+S saves the page, Ctrl+O opens a local file, Ctrl+F opens Find, F5 reloads, Ctrl+wheel zooms the page...).
// preventDefault() keeps the event: Emscripten GLFW and ImGui still receive it.
(function () {
  'use strict';

  // Keys the app uses. Space and Enter are left alone: blocking them would also block text characters
  // (ImGui gets typed text from the keypress event).
  function claimsKey(e) {
    if (e.ctrlKey || e.altKey || e.metaKey) return true; // app shortcuts, including keys rebound in the options
    if (/^F([1-9]|1[0-2])$/.test(e.key)) return true;    // F1 help, F5 preview, F11 fullscreen
    switch (e.key) {
      case 'Tab': case 'Backspace': case 'Delete': case 'Escape':
      case 'ArrowUp': case 'ArrowDown': case 'ArrowLeft': case 'ArrowRight':
      case 'Home': case 'End': case 'PageUp': case 'PageDown': case 'Insert':
        return true;
    }
    return false;
  }

  // Keep the browser developer tools reachable.
  function isDevToolsKey(e) {
    return e.key === 'F12' || (e.ctrlKey && e.shiftKey && (e.key === 'I' || e.key === 'J' || e.key === 'C'));
  }

  window.addEventListener('keydown', function (e) {
    if (claimsKey(e) && !isDevToolsKey(e)) e.preventDefault();
  }, { capture: true });

  // Ctrl+wheel (timeline zoom, touchpad pinch) must not zoom the page.
  window.addEventListener('wheel', function (e) {
    if (e.ctrlKey) e.preventDefault();
  }, { capture: true, passive: false });

  var canvas = document.getElementById('canvas');
  if (canvas) {
    // Middle button drags pan the timeline; stop the browser autoscroll on middle click.
    canvas.addEventListener('mousedown', function (e) {
      if (e.button === 1) e.preventDefault();
    }, true);
    // Keep drags (notes, selection box, timeline pan) alive when the pointer leaves the page, like GLFW mouse capture.
    canvas.addEventListener('pointerdown', function (e) {
      if (e.pointerType === 'mouse' && e.button === 0) {
        try { canvas.setPointerCapture(e.pointerId); } catch (err) {}
      }
    }, true);
  }

  // Browser shortcuts that cannot be prevented in a window (Ctrl+N, Ctrl+W, Ctrl+T, Alt+1...)
  // can only be captured in fullscreen through the Keyboard Lock API (Chromium).
  function updateKeyboardLock() {
    var keyboard = navigator.keyboard;
    if (!keyboard || !keyboard.lock) return;
    try {
      if (document.fullscreenElement) {
        var request = keyboard.lock();
        if (request && request.catch) request.catch(function () {});
      } else {
        keyboard.unlock();
      }
    } catch (err) {}
  }
  document.addEventListener('fullscreenchange', updateKeyboardLock);
})();

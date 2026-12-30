// File import/export bridge for the web build.
// Import: a hidden <input type="file">; the picked bytes go into the Emscripten file system under /uploads.
// Export: a prompt asks for a file name; any file written under /saves is downloaded when it is closed.
(function () {
  'use strict';

  function getFS() { return Module.FS; }

  function ensureDirs() {
    var fs = getFS();
    try { fs.mkdirTree('/uploads'); } catch (e) {}
    try { fs.mkdirTree('/saves'); } catch (e) {}
  }

  function cleanName(name) {
    name = String(name || '').replace(/[\\/:*?"<>|\x00-\x1f]/g, '_').trim();
    if (!name || name === '.' || name === '..') name = 'chart';
    return name;
  }

  function withExtension(name, ext) {
    if (!ext) return name;
    var lower = name.toLowerCase();
    var suffix = '.' + String(ext).toLowerCase();
    if (lower.length > suffix.length && lower.slice(-suffix.length) === suffix) return name;
    return name + '.' + ext;
  }

  function download(path, bytes) {
    var name = path.substring(path.lastIndexOf('/') + 1) || 'download';
    var blob = new Blob([bytes], { type: 'application/octet-stream' });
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
    }, 20000);
  }

  var MMWFiles = {
    _seq: 0,
    _hooked: false,

    // Files under /saves are sent to the browser as downloads on close.
    installSaveHook: function () {
      ensureDirs();
      if (MMWFiles._hooked) return;
      MMWFiles._hooked = true;
      var fs = getFS();
      var originalClose = fs.close;
      fs.close = function (stream) {
        var path = null;
        var writable = false;
        try {
          if (stream && typeof stream.path === 'string') path = stream.path;
          writable = !!stream && ((stream.flags & 3) !== 0);
        } catch (e) {}
        var result = originalClose.apply(this, arguments);
        if (path && writable && path.indexOf('/saves/') === 0) {
          try {
            download(path, fs.readFile(path));
          } catch (e) {
            console.error('MMWFiles: download failed: ' + e);
          }
        }
        return result;
      };
    },

    // Opens the browser file picker and copies the picked file into /uploads/<seq>/<name>.
    // Resolves to the virtual path, or '' when the user cancels.
    pickFile: function (title, accept) {
      return new Promise(function (resolve) {
        ensureDirs();
        var input = document.createElement('input');
        input.type = 'file';
        if (accept) input.accept = accept;
        input.style.display = 'none';
        document.body.appendChild(input);
        var done = false;
        function finish(path) {
          if (done) return;
          done = true;
          try { input.remove(); } catch (e) {}
          resolve(path || '');
        }
        input.addEventListener('change', function () {
          var file = input.files && input.files[0];
          if (!file) { finish(''); return; }
          var reader = new FileReader();
          reader.onload = function () {
            try {
              var bytes = new Uint8Array(reader.result);
              var dir = '/uploads/' + (++MMWFiles._seq);
              var fs = getFS();
              fs.mkdirTree(dir);
              var path = dir + '/' + cleanName(file.name);
              fs.writeFile(path, bytes);
              finish(path);
            } catch (e) {
              console.error('MMWFiles: import failed: ' + e);
              finish('');
            }
          };
          reader.onerror = function () { finish(''); };
          reader.readAsArrayBuffer(file);
        });
        input.addEventListener('cancel', function () { finish(''); });
        input.click();
      });
    },

    // Asks for a save name and returns a fresh virtual path under /saves, or '' when the user cancels.
    saveDialog: function (title, defaultName, ext) {
      ensureDirs();
      var suggested = withExtension(cleanName(defaultName), ext);
      var answer = window.prompt(title || 'Save file', suggested);
      if (answer === null) return '';
      var name = withExtension(cleanName(answer), ext);
      var dir = '/saves/' + (++MMWFiles._seq);
      getFS().mkdirTree(dir);
      return dir + '/' + name;
    },
  };

  window.MMWFiles = MMWFiles;
})();

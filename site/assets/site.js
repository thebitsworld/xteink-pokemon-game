// Theme toggle, current-page marker and language switch shared by every page.
(function () {
  var root = document.documentElement;
  try {
    var stored = localStorage.getItem('xpg-theme');
    root.dataset.theme = stored || (matchMedia('(prefers-color-scheme: dark)').matches ? 'dark' : 'light');
  } catch (e) {}
  document.addEventListener('DOMContentLoaded', function () {
    var button = document.querySelector('.theme-toggle');
    if (button) {
      var label = function () {
        button.textContent = root.dataset.theme === 'dark' ? '☀' : '☾';
      };
      label();
      button.addEventListener('click', function () {
        root.dataset.theme = root.dataset.theme === 'dark' ? 'light' : 'dark';
        try { localStorage.setItem('xpg-theme', root.dataset.theme); } catch (e) {}
        label();
      });
    }
    var here = location.pathname.split('/').pop() || 'index.html';
    document.querySelectorAll('.nav a').forEach(function (a) {
      if (a.getAttribute('href') === here) a.setAttribute('aria-current', 'page');
    });
    // The language switch opens the same page in the other language, keeping ?device= and the like.
    document.querySelectorAll('.lang-switch a').forEach(function (a) {
      var base = a.getAttribute('href');
      var follow = function () { a.href = base + location.search + location.hash; };
      follow();
      a.addEventListener('click', follow);
    });
  });
})();


(function () {
  var root = document.documentElement;
  var saved = null;
  try { saved = localStorage.getItem('rfg-theme'); } catch (e) {}
  if (/[?&]theme=dark/.test(location.search)) saved = 'dark';
  if (/[?&]theme=light/.test(location.search)) saved = 'light';
  if (saved) root.setAttribute('data-theme', saved);
  var themeBtn = document.getElementById('theme-toggle');
  if (themeBtn) themeBtn.addEventListener('click', function () {
    var next = root.getAttribute('data-theme') === 'dark' ? 'light' : 'dark';
    root.setAttribute('data-theme', next);
    try { localStorage.setItem('rfg-theme', next); } catch (e) {}
  });

  var menuBtn = document.getElementById('menu-toggle');
  if (menuBtn) menuBtn.addEventListener('click', function () {
    document.body.classList.toggle('nav-open');
  });

  document.querySelectorAll('.example').forEach(function (ex) {
    ex.querySelectorAll('.tab').forEach(function (tab) {
      tab.addEventListener('click', function () {
        ex.querySelectorAll('.tab').forEach(function (t) { t.classList.remove('is-active'); });
        ex.querySelectorAll('.example-code').forEach(function (p) { p.hidden = true; });
        tab.classList.add('is-active');
        var pane = document.getElementById(tab.dataset.tab);
        if (pane) pane.hidden = false;
      });
    });
  });

  var overlay = document.getElementById('search-overlay');
  var input = document.getElementById('search-input');
  var results = document.getElementById('search-results');
  var index = window.SEARCH_INDEX || [];

  function openSearch() {
    if (!overlay) return;
    overlay.classList.add('open');
    setTimeout(function () { input.focus(); }, 20);
  }
  function closeSearch() { if (overlay) overlay.classList.remove('open'); }

  document.querySelectorAll('[data-search]').forEach(function (b) {
    b.addEventListener('click', openSearch);
  });
  document.addEventListener('keydown', function (e) {
    if ((e.metaKey || e.ctrlKey) && e.key === 'k') { e.preventDefault(); openSearch(); }
    if (e.key === 'Escape') closeSearch();
  });
  if (overlay) overlay.addEventListener('click', function (e) {
    if (e.target === overlay) closeSearch();
  });

  function render(q) {
    q = q.trim().toLowerCase();
    if (!q) { results.innerHTML = '<div class="search-empty">Type to search titles, headings, and body text.</div>'; return; }
    var hits = [];
    index.forEach(function (page) {
      var hay = (page.t + ' ' + page.h.join(' ') + ' ' + page.x).toLowerCase();
      var pos = hay.indexOf(q);
      if (pos < 0) return;
      var score = page.t.toLowerCase().indexOf(q) === 0 ? 0 : (pos < 200 ? 1 : 2);
      hits.push({ page: page, score: score, pos: pos });
    });
    hits.sort(function (a, b) { return a.score - b.score; });
    if (!hits.length) { results.innerHTML = '<div class="search-empty">No matches.</div>'; return; }
    results.innerHTML = hits.slice(0, 12).map(function (h) {
      var raw = (h.page.t + ' ' + h.page.h.join(' ') + ' ' + h.page.x);
      var low = raw.toLowerCase();
      var at = low.indexOf(q);
      var start = Math.max(0, at - 60), end = Math.min(raw.length, at + q.length + 90);
      var snip = (start > 0 ? '&hellip;' : '') + raw.slice(start, end).replace(/[<>]/g, '') + (end < raw.length ? '&hellip;' : '');
      return '<a href="' + h.page.u + '"><b>' + h.page.t + '</b><span>' + h.page.p + ' &middot; ' + snip + '</span></a>';
    }).join('');
  }
  function pagePart(p) { return (p.h[0] || '').replace(/[<>]/g, ''); }
  if (input) {
    input.addEventListener('input', function () { render(input.value); });
    render('');
  }

  var headings = Array.prototype.slice.call(document.querySelectorAll('.article h2[id]'));
  var tocLinks = Array.prototype.slice.call(document.querySelectorAll('.toc a'));
  if (headings.length && tocLinks.length) {
    var obs = new IntersectionObserver(function (entries) {
      entries.forEach(function (en) {
        if (!en.isIntersecting) return;
        tocLinks.forEach(function (a) {
          a.classList.toggle('active', a.getAttribute('href') === '#' + en.target.id);
        });
      });
    }, { rootMargin: '-20% 0px -70% 0px' });
    headings.forEach(function (h) { obs.observe(h); });
  }
})();

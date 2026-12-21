(function () {
  'use strict';
  var reduce = window.matchMedia('(prefers-reduced-motion: reduce)').matches;
  var $ = function (s, c) { return (c || document).querySelector(s); };

  /* Android version and exact signed APK move together. Desktop links are versioned separately in the static page. */
  fetch('version.json', { cache: 'no-cache' })
    .then(function (r) { return r.ok ? r.json() : null; })
    .then(function (v) {
      if (!v || !/^\d+\.\d+\.\d+$/.test(String(v.version))) return;
      var label = 'v' + String(v.version);
      if (v.tag !== label) return;
      var repo = 'https://github.com/PouryaFA81/Dewtype/releases/';
      var filename = 'dewtype-' + label + '.apk';
      document.querySelectorAll('[data-version]').forEach(function (el) { el.textContent = label; });
      document.querySelectorAll('[data-android-filename]').forEach(function (el) { el.textContent = filename; });
      document.querySelectorAll('[data-android-release]').forEach(function (el) { el.href = repo + 'tag/' + label; });
      document.querySelectorAll('[data-android-download]').forEach(function (el) { el.href = repo + 'download/' + label + '/' + filename; });
    })
    .catch(function () {});

  /* nav: solid glass after scroll, mobile menu */
  var nav = $('#nav'), burger = $('#burger'), links = $('#navlinks');
  function onScroll() { nav.classList.toggle('scrolled', window.scrollY > 12); }
  onScroll();
  window.addEventListener('scroll', onScroll, { passive: true });
  burger.addEventListener('click', function () {
    var open = burger.getAttribute('aria-expanded') !== 'true';
    burger.setAttribute('aria-expanded', open);
    links.classList.toggle('open', open);
    nav.classList.toggle('menu-open', open);
  });
  links.addEventListener('click', function (e) {
    if (e.target.tagName === 'A') { burger.setAttribute('aria-expanded', 'false'); links.classList.remove('open'); nav.classList.remove('menu-open'); }
  });

  /* scroll reveal */
  var items = document.querySelectorAll('.reveal');
  if ('IntersectionObserver' in window && !reduce) {
    var io = new IntersectionObserver(function (es) {
      es.forEach(function (e) { if (e.isIntersecting) { e.target.classList.add('in'); io.unobserve(e.target); } });
    }, { threshold: 0.12, rootMargin: '0px 0px -6% 0px' });
    items.forEach(function (el) { io.observe(el); });
  } else { items.forEach(function (el) { el.classList.add('in'); }); }

  /* FAQ: one open at a time */
  var ds = document.querySelectorAll('.faq details');
  ds.forEach(function (d) {
    d.addEventListener('toggle', function () { if (d.open) ds.forEach(function (o) { if (o !== d) o.open = false; }); });
  });

  /* hero demo: tap -> speak -> process -> text */
  var scene = $('#scene'), typed = $('#typed'), caption = $('#caption'), input = $('#sceneInput');
  if (!scene) return;
  var lines = [
    { t: 'Let’s meet at the café at six. I’ll bring the notes.', dir: 'ltr', cap: ['Tap the droplet', 'Speak naturally', 'Recognised on your phone', 'Text appears'] },
    { t: 'Nos vemos en el café a las seis.', dir: 'ltr', cap: ['Tap the droplet', 'Speak in your language', 'Recognised on your phone', 'Text appears'] },
    { t: 'نلتقي في المقهى الساعة السادسة.', dir: 'rtl', cap: ['Tap the droplet', 'Right-to-left works too', 'Recognised on your phone', 'Text appears, right to left'] }
  ];
  var idx = 0, timers = [];
  function later(fn, ms) { timers.push(setTimeout(fn, ms)); }
  function state(s, c) { scene.dataset.state = s; if (c) caption.textContent = c; }
  function show(line) { typed.textContent = line.t; input.setAttribute('dir', line.dir); }
  if (reduce) { show(lines[0]); state('done', 'Text appears'); return; }

  function cycle() {
    var L = lines[idx % lines.length]; idx++;
    typed.textContent = ''; input.setAttribute('dir', L.dir);
    state('idle', L.cap[0]);
    later(function () { state('recording', L.cap[1]); }, 1100);
    later(function () { state('processing', L.cap[2]); }, 3900);
    later(function () {
      state('typing', L.cap[3]);
      var i = 0, chars = Array.from(L.t);
      (function step() {
        if (i >= chars.length) { later(function () { state('done'); }, 250); return; }
        typed.textContent += chars[i++]; later(step, 32);
      })();
    }, 5100);
    later(cycle, 5100 + Array.from(L.t).length * 32 + 3800);
  }
  /* run only while visible, and pause when the tab is hidden */
  var running = false;
  function start() { if (!running) { running = true; cycle(); } }
  function stop() { running = false; timers.forEach(clearTimeout); timers = []; }
  if ('IntersectionObserver' in window) {
    new IntersectionObserver(function (es) { es[0].isIntersecting ? start() : stop(); }, { threshold: 0.2 }).observe(scene);
  } else start();
  document.addEventListener('visibilitychange', function () { if (document.hidden) stop(); else if (!running) start(); });
})();

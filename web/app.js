/* Tornada 3D — page logic around the WebAssembly game.
 *
 * The C++ game (tornado.js/.wasm) owns the simulation. This file owns the
 * page: loading, menus, settings, touch/gamepad input, the end-of-run panel,
 * local history and the global leaderboard (/api/v2, see server/).
 *
 * No inline scripts or styles anywhere, so the CSP needs no 'unsafe-inline'.
 * User-facing strings are written in Romanian and go through t(), which
 * looks up the English text in i18n.js when the page is in English.
 */
(function () {
    'use strict';

    // ── Constants shared with the C++ side (src/web_bridge.h) ─────────
    var STAT = {
        SCORE: 0, WAVE: 1, HOUSES: 2, TREES: 3, PROPS: 4, ANIMALS: 5, VEHICLES: 6,
        BIRDS: 7, MAX_COMBO: 8, RUN_TIME: 9, MODE: 10, DIFFICULTY: 11, ENDLESS: 12,
        DESTROYED: 13, PHASE: 14, TORNADO_X10: 15, EF_SCALE: 16,
        WAVE_DESTROYED: 17, WAVE_TARGET: 18, COMBO_COUNT: 19, COMBO_MULT_X10: 20,
        TA_REMAINING_X10: 21, FADE_PCT: 22, WEATHER_PCT: 23, ANNOUNCE_PCT: 24,
        TOR_DIST_M: 25, TOR_BEARING_DEG: 26, PU_MASK: 27
    };
    var SECTORS = [
        'Pășunea Lină', 'Valea Fermei', 'Drumul Județean', 'Pădurea de Brazi',
        'Satul de pe Lac', 'Câmpia Silozurilor', 'Cartierul de Vest',
        'Creasta Furtunii', 'Orașul Vechi', 'Ochiul Apocalipsei'
    ];
    var POWERUP_NAMES = ['Viteză', 'Mărime ×2', 'Magnet', 'Scut', 'Scor ×2', 'Îngheț'];
    var SKINS = [
        { id: 0, name: 'Furtună', req: 0 },
        { id: 1, name: 'Foc', req: 3 },
        { id: 2, name: 'Gheață', req: 7 },
        { id: 3, name: 'Plasmă', req: 12 },
        { id: 4, name: 'Aur', req: 18 }
    ];
    var PHASE = { PLAYING: 0, ANNOUNCE: 1, VICTORY: 2, GAME_OVER: 3, MENU: 4 };
    var OUTCOME = { VICTORY: 0, GAME_OVER: 1, TIME_UP: 2 };
    var MODES = ['classic', 'timeattack', 'daily'];          // = RunMode in src/web_bridge.h
    var MODE_LABELS = ['Clasic', 'Time Attack', 'Provocarea zilei'];
    var DAILY = 2;
    var DIFF_LABELS = ['Ușor', 'Normal', 'Greu'];
    var API = '/api/v2';
    var NAME_RE = /^[A-Za-z0-9 _.\-]{1,16}$/;
    var NUM = new Intl.NumberFormat('ro-RO');      // replaced by applyLanguage()

    var IS_TOUCH = (window.matchMedia && matchMedia('(pointer: coarse)').matches) ||
                   navigator.maxTouchPoints > 0;
    var IS_IOS = /iPad|iPhone|iPod/.test(navigator.userAgent || '') ||
                 (navigator.platform === 'MacIntel' && navigator.maxTouchPoints > 1);
    var PREFERS_REDUCED = !!(window.matchMedia && matchMedia('(prefers-reduced-motion: reduce)').matches);

    // ── Tiny helpers ──────────────────────────────────────────────────
    function $(sel, root) { return (root || document).querySelector(sel); }
    function $all(sel, root) { return Array.prototype.slice.call((root || document).querySelectorAll(sel)); }
    function fmt(n) { return NUM.format(n | 0); }
    function clamp(v, a, b) { return Math.min(b, Math.max(a, v)); }
    function fmtTime(sec) {
        sec = Math.max(0, sec | 0);
        return Math.floor(sec / 60) + ':' + ('0' + (sec % 60)).slice(-2);
    }

    // localStorage can throw (private mode, blocked storage): never let it break the game.
    var store = {
        get: function (key, fallback) {
            try {
                var v = localStorage.getItem(key);
                return v === null ? fallback : JSON.parse(v);
            } catch (e) { return fallback; }
        },
        getRaw: function (key, fallback) {
            try { var v = localStorage.getItem(key); return v === null ? fallback : v; }
            catch (e) { return fallback; }
        },
        set: function (key, value) {
            try { localStorage.setItem(key, typeof value === 'string' ? value : JSON.stringify(value)); }
            catch (e) { /* storage unavailable */ }
        },
        remove: function (key) { try { localStorage.removeItem(key); } catch (e) { /* ignore */ } }
    };

    var KEYS = {
        settings: 'tornado3d_settings', scores: 'tornado3d_scores', name: 'tornado3d_name',
        player: 'tornado3d_player', tutorial: 'tornado3d_seen_tutorial', profile: 'tornado3d_profile'
    };

    function toast(msg, ms) {
        var box = $('#toasts');
        var el = document.createElement('div');
        el.className = 'toast';
        el.textContent = msg;
        box.appendChild(el);
        while (box.children.length > 3) box.removeChild(box.firstChild);
        setTimeout(function () {
            el.classList.add('leaving');
            setTimeout(function () { if (el.parentNode) el.parentNode.removeChild(el); }, 300);
        }, ms || 2600);
    }

    // ── Settings ──────────────────────────────────────────────────────
    var defaults = {
        quality: 'auto', volume: 0.8, muted: false, haptics: true,
        reducedMotion: PREFERS_REDUCED, fps: false, difficulty: 1, lang: 'auto',
        skin: 0, cameraFollow: false
    };
    var settings = (function () {
        var s = store.get(KEYS.settings, {}) || {};
        var out = {};
        Object.keys(defaults).forEach(function (k) { out[k] = (k in s) ? s[k] : defaults[k]; });
        if (out.quality !== 'auto' && [0, 1, 2].indexOf(out.quality) < 0) out.quality = 'auto';
        if ([0, 1, 2].indexOf(out.difficulty) < 0) out.difficulty = 1;
        if (['auto', 'ro', 'en'].indexOf(out.lang) < 0) out.lang = 'auto';
        if ([0, 1, 2, 3, 4].indexOf(out.skin) < 0) out.skin = 0;
        out.cameraFollow = !!out.cameraFollow;
        out.volume = clamp(+out.volume || 0, 0, 1);
        return out;
    })();
    function saveSettings() { store.set(KEYS.settings, settings); }

    // ── Language ──────────────────────────────────────────────────────
    // Romanian is the page's own language (HTML, title, search engines);
    // English comes from the dictionary in i18n.js, keyed by the Romanian
    // text. The static page is translated in place (text nodes plus a few
    // attributes, originals kept for switching back); everything this file
    // builds goes through t(). The game's HUD gets set_language().
    var EN = window.TORNADO_EN || {};
    var lang = 'ro';
    var pageTranslated = false;
    var PAGE_TITLE = document.title;
    // Elements whose text this file writes itself: the page walker skips
    // them and they are re-rendered when the language changes.
    var DYNAMIC = '#load-text, #global-stats, #build-label, #btn-lang, #error-title, #error-text, #daily-sub, ' +
                  '#end-title, #end-sub, #end-score, #end-stats, #end-unlocks, #submit-status, #btn-submit, ' +
                  '#scores-body, #scores-status, #profile-since, #profile-stats, #ach-list, #ach-count, ' +
                  '#profile-skins, #settings-skins, #skin-hint, ' +
                  '#hud-score, #hud-combo, #hud-counts, #hud-scale, #hud-fading, #hud-powerups, ' +
                  '#hud-dist, #hud-ef, #hud-wave, #hud-sector, #hud-prog-text, ' +
                  '#wb-kicker, #wb-title, #wb-ef, #wb-sub, ' +
                  '#fps, #volume-out, #toasts, #btn-pause, #btn-fullscreen';
    var I18N_ATTRS = ['aria-label', 'title', 'placeholder'];
    var originals = new WeakMap();        // text node -> Romanian text, element -> {attr: text}
    // Search engines render pages with an English browser; they get the
    // page's declared language so the indexed text matches lang/title/meta.
    var IS_CRAWLER = /bot\b|crawl|spider|slurp|lighthouse|inspectiontool/i.test(navigator.userAgent || '');

    function t(ro, vars) {
        var s = lang === 'en' && Object.prototype.hasOwnProperty.call(EN, ro) ? EN[ro] : ro;
        if (!vars) return s;
        return s.replace(/\{(\w+)\}/g, function (m, k) { return k in vars ? String(vars[k]) : m; });
    }

    // 'ro' or 'en' from the browser's preferred languages (first match
    // wins); anything else gets English.
    function detectLang() {
        var list = (navigator.languages && navigator.languages.length) ? navigator.languages : [navigator.language || ''];
        for (var i = 0; i < list.length; i++) {
            var primary = String(list[i]).toLowerCase().split('-')[0];
            if (primary === 'ro' || primary === 'mo') return 'ro';
            if (primary === 'en') return 'en';
        }
        return 'en';
    }
    function wantedLang() {
        if (settings.lang === 'ro' || settings.lang === 'en') return settings.lang;
        return IS_CRAWLER ? 'ro' : detectLang();
    }

    function translateText(s) {
        var key = s.replace(/\s+/g, ' ').trim();
        var out = t(key);
        return out === key ? s : s.match(/^\s*/)[0] + out + s.match(/\s*$/)[0];
    }
    function translatePage() {
        if (lang === 'ro' && !pageTranslated) return;     // still the original markup
        pageTranslated = true;
        var walker = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT, {
            acceptNode: function (n) {
                var p = n.parentElement;
                return p && /\S/.test(n.nodeValue) && !p.closest('script, style, noscript, svg, ' + DYNAMIC)
                    ? NodeFilter.FILTER_ACCEPT : NodeFilter.FILTER_SKIP;
            }
        });
        for (var n = walker.nextNode(); n; n = walker.nextNode()) {
            if (!originals.has(n)) originals.set(n, n.nodeValue);
            n.nodeValue = translateText(originals.get(n));
        }
        $all('[' + I18N_ATTRS.join('], [') + ']').forEach(function (el) {
            if (el.closest(DYNAMIC)) return;
            var o = originals.get(el);
            if (!o) {
                o = {};
                I18N_ATTRS.forEach(function (a) { if (el.hasAttribute(a)) o[a] = el.getAttribute(a); });
                originals.set(el, o);
            }
            Object.keys(o).forEach(function (a) { el.setAttribute(a, translateText(o[a])); });
        });
    }

    function playerName() {
        var n = (store.getRaw(KEYS.name, '') || '').trim();
        return NAME_RE.test(n) ? n : '';
    }
    function setPlayerName(n) {
        n = (n || '').replace(/[^A-Za-z0-9 _.\-]/g, '').slice(0, 16);
        store.set(KEYS.name, n.trim());
        $('#set-name').value = n;
        $('#end-name').value = n;
        return n.trim();
    }
    function cleanNameInput(el) {
        var clean = el.value.replace(/[^A-Za-z0-9 _.\-]/g, '').slice(0, 16);
        if (clean !== el.value) el.value = clean;
        return clean.trim();
    }

    // Random per-device key that "owns" the chosen name on the server.
    function playerKey() {
        var k = store.getRaw(KEYS.player, '');
        if (!/^[A-Za-z0-9_-]{22,64}$/.test(k)) {
            var bytes = new Uint8Array(24);
            crypto.getRandomValues(bytes);
            k = btoa(String.fromCharCode.apply(null, bytes))
                .replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
            store.set(KEYS.player, k);
        }
        return k;
    }

    // ── Daily challenge ───────────────────────────────────────────────
    // Everyone plays the same world on a given UTC day: its seed is a hash
    // of the date, and the server ranks a daily run against that day only.
    function utcDay(offsetDays) {
        return new Date(Date.now() - (offsetDays || 0) * 86400000).toISOString().slice(0, 10);
    }
    function dailySeed(day) {                       // FNV-1a, never 0 (0 = classic world)
        var h = 0x811c9dc5;
        for (var i = 0; i < day.length; i++) { h ^= day.charCodeAt(i); h = Math.imul(h, 0x01000193); }
        return (h >>> 0) || 1;
    }
    function fmtDay(day) {
        try {
            return new Intl.DateTimeFormat(lang === 'en' ? 'en-US' : 'ro-RO',
                { day: 'numeric', month: 'long', timeZone: 'UTC' }).format(new Date(day + 'T12:00:00Z'));
        } catch (e) { return day; }
    }
    function untilNextDay() {
        var mins = Math.max(1, Math.ceil((86400000 - Date.now() % 86400000) / 60000));
        return mins >= 60 ? Math.floor(mins / 60) + ' h ' + (mins % 60) + ' min' : mins + ' min';
    }
    function bestLocalDaily(day) {
        var list = store.get(KEYS.scores, []);
        return (Array.isArray(list) ? list : []).reduce(function (m, x) {
            return x.mode === DAILY && x.day === day ? Math.max(m, x.score | 0) : m;
        }, 0);
    }
    function renderDailyButton() {
        var best = bestLocalDaily(utcDay());
        $('#daily-sub').textContent = best
            ? t('Recordul tău azi: {score} · nouă hartă în {time}', { score: fmt(best), time: untilNextDay() })
            : t('Aceeași lume pentru toți · nouă hartă în {time}', { time: untilNextDay() });
    }

    // ── State ─────────────────────────────────────────────────────────
    var state = {
        ready: false,
        inRun: false,         // a run has been started from the menu
        paused: false,
        mode: 0,
        run: null,            // {id, mode, difficulty, submitted, promise}
        lastEnd: null,        // stats of the last finished run
        quality: 2,           // effective quality level 0..2
        dprCap: 2,
        wakeLock: null,
        gamepad: false
    };

    function M(name) {
        var fn = window.Module && Module['_' + name];
        return typeof fn === 'function' ? fn : null;
    }
    function call(name) {
        var fn = M(name);
        if (!fn) return 0;
        return fn.apply(null, Array.prototype.slice.call(arguments, 1));
    }
    function stat(which) { return call('get_run_stat', which) | 0; }
    function phase() { return state.ready ? stat(STAT.PHASE) : PHASE.MENU; }
    function runActive() {
        var p = phase();
        return state.inRun && (p === PHASE.PLAYING || p === PHASE.ANNOUNCE);
    }

    // ── Canvas sizing ─────────────────────────────────────────────────
    // The drawing buffer must match the display size in device pixels; the
    // DPR cap follows the quality level (rendering resolution is what
    // costs the most on phones).
    var canvas = $('#canvas');
    var stage = $('#stage');
    function resizeCanvas() {
        var dpr = Math.min(window.devicePixelRatio || 1, state.dprCap);
        var w = Math.max(1, Math.round(stage.clientWidth * dpr));
        var h = Math.max(1, Math.round(stage.clientHeight * dpr));
        var maxPix = IS_TOUCH ? 2.6e6 : 8.3e6;
        if (w * h > maxPix) { var k = Math.sqrt(maxPix / (w * h)); w = Math.round(w * k); h = Math.round(h * k); }
        if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
    }
    window.addEventListener('resize', resizeCanvas);
    if (window.visualViewport) visualViewport.addEventListener('resize', resizeCanvas);
    if (window.ResizeObserver) new ResizeObserver(resizeCanvas).observe(stage);
    canvas.addEventListener('contextmenu', function (e) { e.preventDefault(); });

    // ── Applying settings to the game ─────────────────────────────────
    function applyQuality() {
        var q = settings.quality === 'auto' ? (state.autoQuality != null ? state.autoQuality : (IS_TOUCH ? 1 : 2))
                                            : settings.quality;
        state.quality = q;
        state.dprCap = [1, 1.5, 2][q];
        call('set_quality', q);
        resizeCanvas();
    }
    function effectiveVolume() { return settings.muted ? 0 : settings.volume; }
    function applyAudio(fromGesture) {
        window._tornadoVolume = effectiveVolume();
        var a = window._tornadoAudio;
        if (a && a.master) a.master.gain.value = window._tornadoVolume;
        if (fromGesture && window._tornadoVolume > 0) {
            setPlaybackSession();
            if (a && a.ctx && a.ctx.state !== 'running') a.ctx.resume().catch(function () {});
        }
        syncIosAudio(!!fromGesture);
        call('toggle_sound', settings.muted || settings.volume === 0 ? 1 : 0);
        var btn = $('#btn-sound');
        var on = !settings.muted;
        btn.setAttribute('aria-pressed', String(on));
        btn.querySelector('use').setAttribute('href', on ? '#i-sound' : '#i-mute');
    }
    function applyAll() {
        applyLanguage();
        applyQuality();
        applyAudio();
        call('set_difficulty', settings.difficulty);
        call('set_reduced_motion', settings.reducedMotion ? 1 : 0);
        call('set_camera_follow', settings.cameraFollow ? 1 : 0);
        applySkin();
        $('#fps').hidden = !settings.fps;
        syncSettingsUi();
    }

    // Haptics toggle: the game calls navigator.vibrate directly.
    (function wrapVibrate() {
        if (!navigator.vibrate) return;
        var real = navigator.vibrate.bind(navigator);
        try {
            navigator.vibrate = function (p) { return settings.haptics ? real(p) : false; };
        } catch (e) { /* read-only in some engines: haptics stay on */ }
    })();

    // ── Keyboard guard ────────────────────────────────────────────────
    // Emscripten's GLFW listens for keys on window in the capture phase and
    // calls preventDefault() on Backspace/Tab, which broke editing the name
    // field, and WASD typed into an input moved the camera. This listener is
    // registered before tornado.js loads, so it runs first and keeps keys
    // away from the game whenever the page (not the game) has the keyboard.
    function isTyping(t) {
        return t && (t.tagName === 'INPUT' || t.tagName === 'TEXTAREA' ||
                     t.tagName === 'SELECT' || t.isContentEditable);
    }
    function openDialog() { return $('dialog[open]'); }

    function onKeyCapture(e) {
        if (e.type === 'keyup') return;          // let releases through: no stuck keys
        if (isTyping(e.target)) { e.stopImmediatePropagation(); return; }
        var dlg = openDialog();
        var code = e.code;
        if (dlg) {
            e.stopImmediatePropagation();
            if (e.type !== 'keydown' || e.repeat) return;
            if (dlg.id === 'dlg-end') {
                if (code === 'KeyR') $('#btn-again').click();
                else if (code === 'KeyE' && !$('#btn-endless').hidden) $('#btn-endless').click();
                else if (code === 'KeyC') share();
            } else if (dlg.id === 'dlg-pause' && (code === 'KeyP')) {
                resume();
            }
            return;
        }
        if (!state.inRun) {                       // start screen
            e.stopImmediatePropagation();
            if (e.type === 'keydown' && code === 'Enter' && e.target === document.body && state.ready) startRun(0);
            return;
        }
        if (e.type !== 'keydown' || e.repeat) return;
        switch (code) {
            case 'KeyP': case 'Escape': togglePause(); break;
            case 'KeyM': toggleMute(); break;
            case 'KeyF': toggleFullscreen(); break;
            case 'KeyC': share(); break;
            case 'KeyR': restartPressed(); break;
            case 'Space': e.preventDefault(); call('snap_camera_to_tornado'); break;
            case 'KeyV': toggleCameraFollow(); break;
            default: break;
        }
    }

    // ── Audio unlock (must happen inside a user gesture) ──────────────
    // iOS Safari & WKWebView (Chrome/Brave on iOS) keep Web Audio in the
    // Ambient category (muted whenever the hardware silent switch is on) and
    // can put AudioContext into a non-standard "interrupted" state. Setting
    // navigator.audioSession.type = 'playback' plus a same-origin silent MP3
    // keeps the Playback audio session active while unmuted and visible.
    var iosAudio = null;
    function setPlaybackSession() {
        if (navigator.audioSession && navigator.audioSession.type !== 'playback') {
            try { navigator.audioSession.type = 'playback'; } catch (e) { /* ignore */ }
        }
    }
    function syncIosAudio(fromGesture) {
        if (!IS_IOS) return;
        var wantPlay = !document.hidden && !state.paused && effectiveVolume() > 0;
        if (!wantPlay) {
            if (iosAudio && !iosAudio.paused) iosAudio.pause();
            return;
        }
        if (!fromGesture && !iosAudio) return;
        if (!iosAudio) {
            iosAudio = document.createElement('audio');
            iosAudio.src = 'silence.mp3';
            iosAudio.loop = true;
            iosAudio.playsInline = true;
            iosAudio.setAttribute('playsinline', '');
            iosAudio.setAttribute('webkit-playsinline', '');
            iosAudio.setAttribute('x-webkit-airplay', 'deny');
            iosAudio.preload = 'auto';
        }
        if (iosAudio.paused) {
            var p = iosAudio.play();
            if (p && p.catch) p.catch(function () {});
        }
    }
    function unlockAudio() {
        var a = window._tornadoAudio;
        var iosOk = !IS_IOS || effectiveVolume() === 0 || state.paused || (iosAudio && !iosAudio.paused);
        if (state.ready && a && a.ctx && a.ctx.state === 'running' && iosOk) return;
        setPlaybackSession();
        syncIosAudio(true);
        if (!state.ready) return;
        call('notify_user_gesture');
        a = window._tornadoAudio;
        if (!a || !a.ctx) return;
        if (a.master) a.master.gain.value = effectiveVolume();
        if (a.ctx.state !== 'running') {
            var r = a.ctx.resume();
            if (r && r.catch) r.catch(function () {});
            try {
                var src = a.ctx.createBufferSource();
                src.buffer = a.ctx.createBuffer(1, 1, a.ctx.sampleRate || 44100);
                src.connect(a.ctx.destination);
                src.start(0);
            } catch (e) { /* ignore */ }
        }
    }
    // Registered first (capture) so the key guard below cannot swallow it.
    // Kept attached with a fast-path check so iOS "interrupted" contexts recover on the next tap.
    window.addEventListener('touchstart', unlockAudio, { capture: true, passive: true });
    window.addEventListener('touchend', unlockAudio, { capture: true, passive: true });
    window.addEventListener('pointerup', unlockAudio, { capture: true, passive: true });
    window.addEventListener('click', unlockAudio, true);
    window.addEventListener('keydown', unlockAudio, true);
    window.addEventListener('keydown', onKeyCapture, true);
    window.addEventListener('keypress', onKeyCapture, true);

    // ── Dialog management ─────────────────────────────────────────────
    // Any dialog opened during a run pauses the game; closing the last one
    // resumes it unless the player paused on purpose.
    function showDialog(id) {
        var d = document.getElementById(id);
        if (d.open) return d;
        if (runActive() && !state.paused) {
            setPaused(true);
            d.dataset.autoPaused = '1';
        }
        if (typeof d.showModal === 'function') d.showModal(); else d.setAttribute('open', '');
        return d;
    }
    function closeDialog(id) {
        var d = typeof id === 'string' ? document.getElementById(id) : id;
        if (d && d.open) d.close();
    }
    $all('dialog').forEach(function (d) {
        d.addEventListener('close', function () {
            if (d.dataset.autoPaused) {
                delete d.dataset.autoPaused;
                if (!openDialog() && state.inRun) setPaused(false);
            }
            if (state.inRun && !openDialog()) canvas.focus({ preventScroll: true });
        });
        // Click on the backdrop closes non-critical dialogs
        d.addEventListener('click', function (e) {
            if (e.target === d && d.id !== 'dlg-end') d.close();
        });
        $all('[data-close]', d).forEach(function (b) { b.addEventListener('click', function () { d.close(); }); });
    });
    // The end-of-run panel needs an explicit choice
    $('#dlg-end').addEventListener('cancel', function (e) { e.preventDefault(); });
    // Esc on the pause menu resumes
    $('#dlg-pause').addEventListener('cancel', function (e) { e.preventDefault(); resume(); });

    // ── Pause ─────────────────────────────────────────────────────────
    function setPaused(p) {
        state.paused = p;
        call('set_paused', p ? 1 : 0);
        var btn = $('#btn-pause');
        btn.querySelector('use').setAttribute('href', p ? '#i-play' : '#i-pause');
        syncHudLabels();
        syncIosAudio(false);
        if (p) releaseWakeLock(); else if (state.inRun) requestWakeLock();
    }
    // Pause/fullscreen buttons change label with their state (and language).
    function syncHudLabels() {
        var pl = t(state.paused ? 'Continuă (P)' : 'Pauză (P)');
        var fl = t(fsElement() ? 'Ieși din ecran complet (F)' : 'Ecran complet (F)');
        [['#btn-pause', pl], ['#btn-fullscreen', fl]].forEach(function (b) {
            var el = $(b[0]);
            el.setAttribute('aria-label', b[1]);
            el.title = b[1];
        });
    }
    function pause() {
        if (!runActive()) return;
        if (!state.paused) setPaused(true);
        var d = document.getElementById('dlg-pause');
        if (!d.open) { if (d.showModal) d.showModal(); else d.setAttribute('open', ''); }
    }
    function resume() {
        $all('dialog[open]').forEach(function (d) { delete d.dataset.autoPaused; d.close(); });
        setPaused(false);
    }
    function togglePause() { if (state.paused) resume(); else pause(); }

    document.addEventListener('visibilitychange', function () {
        var a = window._tornadoAudio;
        if (document.hidden) {
            pause();
            syncIosAudio(false);
            if (a && a.ctx && a.ctx.state === 'running') a.ctx.suspend().catch(function () {});
        } else {
            if (a && a.ctx && a.ctx.state !== 'running' && g_audioUnlocked()) a.ctx.resume().catch(function () {});
            syncIosAudio(false);
            if (state.inRun && !state.paused) requestWakeLock();
        }
    });
    function g_audioUnlocked() { return !!(window._tornadoAudio && window._tornadoAudio.ctx); }
    window.addEventListener('blur', function () { if (state.ready) pause(); });

    // ── Wake lock (keep the phone screen on while playing) ────────────
    function requestWakeLock() {
        if (!('wakeLock' in navigator) || state.wakeLock || document.hidden) return;
        navigator.wakeLock.request('screen').then(function (lock) {
            state.wakeLock = lock;
            lock.addEventListener('release', function () { state.wakeLock = null; });
        }).catch(function () { /* denied / unsupported */ });
    }
    function releaseWakeLock() {
        if (state.wakeLock) { state.wakeLock.release().catch(function () {}); state.wakeLock = null; }
    }

    // ── Fullscreen ────────────────────────────────────────────────────
    var root = document.documentElement;
    var fsSupported = !!(root.requestFullscreen || root.webkitRequestFullscreen);
    function fsElement() { return document.fullscreenElement || document.webkitFullscreenElement; }
    function toggleFullscreen() {
        if (!fsSupported) return;
        if (fsElement()) {
            (document.exitFullscreen || document.webkitExitFullscreen).call(document);
            return;
        }
        var req = (root.requestFullscreen || root.webkitRequestFullscreen).call(root, { navigationUI: 'hide' });
        Promise.resolve(req).then(function () {
            // Phones: landscape is the intended orientation
            if (IS_TOUCH && screen.orientation && screen.orientation.lock) {
                screen.orientation.lock('landscape').catch(function () {});
            }
        }).catch(function () { toast(t('Ecranul complet nu este disponibil aici')); });
    }
    function onFsChange() {
        var on = !!fsElement();
        var btn = $('#btn-fullscreen');
        btn.querySelector('use').setAttribute('href', on ? '#i-shrink' : '#i-expand');
        syncHudLabels();
        setTimeout(resizeCanvas, 60);
    }
    document.addEventListener('fullscreenchange', onFsChange);
    document.addEventListener('webkitfullscreenchange', onFsChange);
    if (!fsSupported) $('#btn-fullscreen').hidden = true;   // iPhone: install as an app instead

    // ── Run lifecycle ─────────────────────────────────────────────────
    function setInRun(on) {
        state.inRun = on;
        document.body.classList.toggle('in-run', on);
        $('#hud').hidden = !on;
        $('#game-hud').hidden = !on;
        $('#touch-layer').hidden = !(on && IS_TOUCH);
        if (!on) $('#wave-banner').hidden = true;
    }

    function startRun(mode) {
        if (!state.ready) return;
        if (!store.getRaw(KEYS.tutorial, '')) {
            // First run: show how to play, start when the player closes it.
            store.set(KEYS.tutorial, '1');
            var d = showDialog('dlg-help');
            d.addEventListener('close', function once() {
                d.removeEventListener('close', once);
                startRun(mode);
            });
            return;
        }
        $all('dialog[open]').forEach(function (d) { delete d.dataset.autoPaused; d.close(); });
        state.mode = mode;
        setInRun(true);
        if (mode === DAILY) {
            state.dailyDay = utcDay();
            call('start_daily', dailySeed(state.dailyDay));   // fires tornado:runstart
        } else {
            call('set_difficulty', settings.difficulty);
            call('start_run', mode);           // fires tornado:runstart
        }
        setPaused(false);
        resizeCanvas();
        canvas.focus({ preventScroll: true });
    }

    function backToMenu() {
        $all('dialog[open]').forEach(function (d) { delete d.dataset.autoPaused; d.close(); });
        call('enter_menu');
        setPaused(false);
        setInRun(false);
        state.run = null;
        releaseWakeLock();
        loadGlobalStats();
        renderDailyButton();
        $('#btn-play').focus({ preventScroll: true });
    }

    var lastRPress = 0;
    function restartPressed() {
        var p = phase();
        var now = Date.now();
        if (p === PHASE.VICTORY || p === PHASE.GAME_OVER || now - lastRPress < 1500) {
            lastRPress = 0;
            startRun(state.mode);
        } else {
            lastRPress = now;
            toast(t('Apasă R din nou pentru restart'), 1500);
        }
    }

    // Server run token, requested as soon as the game reports a new run.
    window.addEventListener('tornado:runstart', function (e) {
        var mode = e.detail.mode | 0, difficulty = e.detail.difficulty | 0;
        var run = { id: null, mode: mode, difficulty: difficulty, submitted: false, error: '' };
        var body = { mode: MODES[mode], difficulty: difficulty };
        if (mode === DAILY) body.day = run.day = state.dailyDay;
        run.promise = fetch(API + '/runs', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify(body),
            credentials: 'same-origin'
        }).then(function (r) {
            return r.json().catch(function () { return {}; }).then(function (j) {
                if (r.ok && j.run) run.id = j.run;
                else run.error = j.error || 'unavailable';
                return run;
            });
        }).catch(function () { return run; });
        state.run = run;
    });

    function readStats() {
        return {
            score: stat(STAT.SCORE), wave: stat(STAT.WAVE),
            houses: stat(STAT.HOUSES), trees: stat(STAT.TREES), props: stat(STAT.PROPS),
            animals: stat(STAT.ANIMALS), vehicles: stat(STAT.VEHICLES), birds: stat(STAT.BIRDS),
            maxCombo: stat(STAT.MAX_COMBO), time: stat(STAT.RUN_TIME),
            mode: stat(STAT.MODE), difficulty: stat(STAT.DIFFICULTY), endless: stat(STAT.ENDLESS),
            destroyed: stat(STAT.DESTROYED), tornado: stat(STAT.TORNADO_X10) / 10,
            efScale: stat(STAT.EF_SCALE)
        };
    }

    // Local history: top 20 across modes; returns true for a new best on this board.
    // If the same run continues into endless mode after victory, update its entry
    // rather than adding a duplicate row for the same run.
    function saveLocal(st) {
        if (st.score <= 0) return false;
        var list = store.get(KEYS.scores, []);
        if (!Array.isArray(list)) list = [];
        var run = state.run;
        var prevIdx = -1;
        if (run && run.localId) {
            for (var i = 0; i < list.length; i++) {
                if (list[i].rid === run.localId) { prevIdx = i; break; }
            }
        }
        var board = list.filter(function (x, idx) {
            return idx !== prevIdx && (x.mode || 0) === st.mode &&
                   (x.difficulty == null ? 1 : x.difficulty) === st.difficulty &&
                   (st.mode !== DAILY || x.day === st.day);
        });
        var best = board.reduce(function (m, x) { return Math.max(m, x.score | 0); }, 0);
        var rid = (run && run.localId) || (Date.now().toString(36) + Math.random().toString(36).slice(2, 6));
        if (run) run.localId = rid;
        var entry = { score: st.score, wave: st.wave, mode: st.mode, difficulty: st.difficulty,
                      date: new Date().toISOString().slice(0, 10), rid: rid };
        if (st.mode === DAILY) entry.day = st.day;
        if (prevIdx >= 0) list[prevIdx] = entry;
        else list.push(entry);
        list.sort(function (a, b) { return b.score - a.score; });
        store.set(KEYS.scores, list.slice(0, 20));
        return st.score > best;
    }

    // ── Profile: lifetime stats + achievements (this device only) ─────
    var COUNTERS = ['houses', 'trees', 'props', 'animals', 'vehicles', 'birds', 'destroyed'];
    function total(key, goal) { return function (s, p) { return p[key] >= goal; }; }
    function count(key, goal) { return function (p) { return [p[key], goal]; }; }
    var ACHIEVEMENTS = [
        { id: 'first', title: 'Prima furtună', desc: 'Termină prima rundă.', test: total('runs', 1) },
        { id: 'wave5', title: 'Uragan în formare', desc: 'Ajungi la valul 5 în modul clasic.',
          test: function (s) { return s.mode === 0 && s.wave >= 5; } },
        { id: 'victory', title: 'Forța naturii', desc: 'Termini toate cele 10 valuri.',
          test: function (s) { return s.mode === 0 && s.outcome === OUTCOME.VICTORY; } },
        { id: 'victory_hard', title: 'Apocalipsă', desc: 'Câștigi pe dificultatea Greu.',
          test: function (s) { return s.mode === 0 && s.outcome === OUTCOME.VICTORY && s.difficulty === 2; } },
        { id: 'endless15', title: 'Fără sfârșit', desc: 'Ajungi la valul 15 în modul infinit.',
          test: function (s) { return s.mode === 0 && s.wave >= 15; } },
        { id: 'combo10', title: 'Lanț de distrugeri', desc: 'Faci un combo de 10.',
          test: function (s) { return s.maxCombo >= 10; } },
        { id: 'combo25', title: 'Reacție în lanț', desc: 'Faci un combo de 25.',
          test: function (s) { return s.maxCombo >= 25; } },
        { id: 'ta10k', title: 'Contra cronometru', desc: '10.000 de puncte în Time Attack.',
          test: function (s) { return s.mode === 1 && s.score >= 10000; } },
        { id: 'ta25k', title: 'Fulger', desc: '25.000 de puncte în Time Attack.',
          test: function (s) { return s.mode === 1 && s.score >= 25000; } },
        { id: 'score50k', title: 'Record de furtună', desc: '50.000 de puncte într-o rundă clasică.',
          test: function (s) { return s.mode === 0 && s.score >= 50000; } },
        { id: 'houses100', title: 'Demolator', desc: '100 de case distruse în total.',
          test: total('houses', 100), progress: count('houses', 100) },
        { id: 'trees250', title: 'Defrișare', desc: '250 de copaci doborâți în total.',
          test: total('trees', 250), progress: count('trees', 250) },
        { id: 'cars50', title: 'Parcare goală', desc: '50 de mașini luate pe sus.',
          test: total('vehicles', 50), progress: count('vehicles', 50) },
        { id: 'animals50', title: 'Ferma zburătoare', desc: '50 de animale prinse în vârtej.',
          test: total('animals', 50), progress: count('animals', 50) },
        { id: 'birds25', title: 'Prin nori', desc: '25 de păsări prinse în zbor.',
          test: total('birds', 25), progress: count('birds', 25) },
        { id: 'destroy1k', title: 'O mie de bucăți', desc: '1.000 de obiecte distruse în total.',
          test: total('destroyed', 1000), progress: count('destroyed', 1000) },
        { id: 'destroy10k', title: 'Cataclism', desc: '10.000 de obiecte distruse în total.',
          test: total('destroyed', 10000), progress: count('destroyed', 10000) },
        { id: 'runs25', title: 'Vânător de furtuni', desc: '25 de runde jucate.',
          test: total('runs', 25), progress: count('runs', 25) },
        { id: 'streak3', title: 'Sezonul uraganelor', desc: 'Joci 3 zile la rând.',
          test: total('streak', 3), progress: count('streak', 3) },
        { id: 'daily1', title: 'Provocare acceptată', desc: 'Termini o provocare a zilei.',
          test: function (s) { return s.mode === DAILY; } },
        { id: 'daily7', title: 'Cronicarul furtunilor', desc: 'Joci provocarea zilei în 7 zile diferite.',
          test: total('dailyDays', 7), progress: count('dailyDays', 7) },
        { id: 'global', title: 'Pe hartă', desc: 'Trimiți un scor în clasamentul global.' },
        { id: 'daily_podium', title: 'Pe podium', desc: 'Intri în primii 3 la provocarea zilei.' },
        { id: 'top10', title: 'Top 10', desc: 'Intri în primii 10 ai unui clasament global.' }
    ];

    function localDay(d) {
        d = d || new Date();
        return d.getFullYear() + '-' + ('0' + (d.getMonth() + 1)).slice(-2) + '-' + ('0' + d.getDate()).slice(-2);
    }
    function dayNumber(iso) {
        var p = String(iso).split('-');
        return Math.round(Date.UTC(+p[0], +p[1] - 1, +p[2]) / 86400000);
    }
    function loadProfile() {
        var p = store.get(KEYS.profile, null);
        if (!p || typeof p !== 'object') p = {};
        var base = { runs: 0, playSeconds: 0, bestClassic: 0, bestTimeAttack: 0, bestWave: 0, bestCombo: 0,
                     victories: 0, streak: 0, firstDay: '', lastDay: '', unlocked: {},
                     bestDaily: 0, dailyDays: 0, lastDailyDay: '' };
        COUNTERS.forEach(function (k) { base[k] = 0; });
        Object.keys(base).forEach(function (k) {
            if (k === 'unlocked' ? typeof p[k] !== 'object' || !p[k]
                                 : typeof p[k] !== typeof base[k]) p[k] = base[k];
        });
        return p;
    }

    function unlock(p, id) {
        if (p.unlocked[id]) return false;
        p.unlocked[id] = localDay();
        return true;
    }

    // Adds a finished run to the profile and returns newly unlocked achievements.
    // After a victory the same run can continue in endless mode and end again,
    // so only what changed since the last report of this run is counted.
    function recordRun(st) {
        var p = loadProfile();
        var run = state.run;
        var prev = run && run.recorded;
        function delta(k) { return Math.max(0, (st[k] | 0) - (prev ? prev[k] | 0 : 0)); }
        if (!prev) p.runs++;
        p.playSeconds += delta('time');
        COUNTERS.forEach(function (k) { p[k] += delta(k); });
        if (st.mode === 0) {
            p.bestClassic = Math.max(p.bestClassic, st.score);
            p.bestWave = Math.max(p.bestWave, st.wave);
        } else if (st.mode === 1) {
            p.bestTimeAttack = Math.max(p.bestTimeAttack, st.score);
        } else if (st.mode === DAILY) {
            p.bestDaily = Math.max(p.bestDaily, st.score);
            if (p.lastDailyDay !== st.day) { p.dailyDays++; p.lastDailyDay = st.day; }
        }
        p.bestCombo = Math.max(p.bestCombo, st.maxCombo);
        if (st.outcome === OUTCOME.VICTORY) p.victories++;

        var today = localDay();
        if (p.lastDay !== today) {
            p.streak = p.lastDay && dayNumber(today) - dayNumber(p.lastDay) === 1 ? p.streak + 1 : 1;
            p.lastDay = today;
        }
        if (!p.firstDay) p.firstDay = today;
        if (run) run.recorded = st;

        var fresh = ACHIEVEMENTS.filter(function (a) { return a.test && a.test(st, p) && unlock(p, a.id); });
        store.set(KEYS.profile, p);
        return fresh;
    }

    // Achievements earned outside a run end (leaderboard results).
    function unlockLater(ids) {
        var p = loadProfile();
        var fresh = ACHIEVEMENTS.filter(function (a) { return ids.indexOf(a.id) >= 0 && unlock(p, a.id); });
        if (!fresh.length) return;
        store.set(KEYS.profile, p);
        showUnlocks(fresh, true);
    }

    function showUnlocks(list, append) {
        var box = $('#end-unlocks');
        if (!append) box.textContent = '';
        list.forEach(function (a) {
            var chip = document.createElement('span');
            chip.className = 'chip-gold';
            chip.title = t(a.desc);
            chip.appendChild(svgIcon('i-medal'));
            chip.appendChild(document.createTextNode(t(a.title)));
            box.appendChild(chip);
        });
        box.hidden = !box.childNodes.length;
        if (list.length && !$('#dlg-end').open) toast(t('Realizare deblocată: {title}', { title: t(list[0].title) }));
    }

    function svgIcon(id) {
        var ns = 'http://www.w3.org/2000/svg';
        var svg = document.createElementNS(ns, 'svg');
        svg.setAttribute('class', 'icon');
        svg.setAttribute('aria-hidden', 'true');
        var use = document.createElementNS(ns, 'use');
        use.setAttribute('href', '#' + id);
        svg.appendChild(use);
        return svg;
    }

    function fmtDuration(sec) {
        var h = Math.floor(sec / 3600), m = Math.floor(sec % 3600 / 60);
        return h ? h + ' h ' + m + ' min' : m + ' min';
    }

    var achFilter = 'all';

    function unlockedAchievementCount(p) {
        p = p || loadProfile();
        return ACHIEVEMENTS.reduce(function (n, a) { return n + (p.unlocked[a.id] ? 1 : 0); }, 0);
    }

    function applySkin() {
        var have = unlockedAchievementCount();
        var s = SKINS[settings.skin] || SKINS[0];
        if (have < s.req) settings.skin = 0;
        call('set_tornado_skin', settings.skin);
    }

    function renderSkins() {
        var have = unlockedAchievementCount();
        var nextLocked = null;
        ['#profile-skins', '#settings-skins'].forEach(function (sel) {
            var box = $(sel);
            if (!box) return;
            box.textContent = '';
            SKINS.forEach(function (sk) {
                var unlocked = have >= sk.req;
                if (!unlocked && !nextLocked) nextLocked = sk;
                var btn = document.createElement('button');
                btn.type = 'button';
                btn.className = 'skin-btn' + (unlocked ? '' : ' locked');
                btn.setAttribute('role', 'radio');
                btn.setAttribute('aria-checked', String(settings.skin === sk.id));
                var label = t(sk.name);
                if (!unlocked) {
                    btn.title = t('Deblocat la {n} realizări ({have}/{n})', { n: sk.req, have: have });
                }
                var sw = document.createElement('span');
                sw.className = 'skin-swatch s' + sk.id;
                sw.setAttribute('aria-hidden', 'true');
                btn.appendChild(sw);
                var txt = document.createElement('span');
                txt.textContent = label;
                btn.appendChild(txt);
                if (!unlocked) btn.appendChild(svgIcon('i-lock'));
                btn.addEventListener('click', function () {
                    if (!unlocked) {
                        toast(t('Mai ai nevoie de {n} realizări pentru stilul „{skin}”',
                                { n: sk.req - have, skin: t(sk.name) }));
                        return;
                    }
                    settings.skin = sk.id;
                    saveSettings();
                    applySkin();
                    renderSkins();
                    toast(t('Stilul „{skin}” este activ', { skin: t(sk.name) }));
                });
                box.appendChild(btn);
            });
        });
        var hint = $('#skin-hint');
        if (hint) {
            hint.textContent = nextLocked
                ? t('Deblocat la {n} realizări ({have}/{n})', { n: nextLocked.req, have: have })
                : '';
        }
    }

    function renderProfile() {
        var p = loadProfile();
        var name = playerName();
        $('#profile-since').textContent = !p.firstDay
            ? t('Încă nu ai terminat nicio rundă. Statisticile apar după prima.')
            : name ? t('Joci din {date} · în clasament ca {name}', { date: p.firstDay, name: name })
                   : t('Joci din {date}', { date: p.firstDay });
        var items = [
            ['Runde', p.runs], ['Timp de joc', fmtDuration(p.playSeconds)], ['Victorii', p.victories],
            ['Obiecte distruse', p.destroyed], ['Case', p.houses], ['Copaci', p.trees],
            ['Mașini', p.vehicles], ['Animale', p.animals], ['Păsări', p.birds],
            ['Record clasic', p.bestClassic], ['Record Time Attack', p.bestTimeAttack],
            ['Val maxim', p.bestWave], ['Combo maxim', '×' + p.bestCombo], ['Zile la rând', p.streak],
            ['Provocări zilnice', p.dailyDays], ['Record la provocare', p.bestDaily]
        ];
        var grid = $('#profile-stats');
        grid.textContent = '';
        items.forEach(function (it) {
            var box = document.createElement('div');
            var dt = document.createElement('dt'); dt.textContent = t(it[0]);
            var dd = document.createElement('dd'); dd.textContent = typeof it[1] === 'number' ? fmt(it[1]) : it[1];
            box.appendChild(dt); box.appendChild(dd); grid.appendChild(box);
        });

        renderSkins();

        var list = $('#ach-list');
        list.textContent = '';
        var done = 0;
        ACHIEVEMENTS.forEach(function (a) {
            var when = p.unlocked[a.id];
            if (when) done++;
            if (achFilter === 'done' && !when) return;
            if (achFilter === 'todo' && when) return;
            var li = document.createElement('li');
            li.className = 'ach' + (when ? ' done' : '');
            li.appendChild(svgIcon(when ? 'i-medal' : 'i-lock'));
            var b = document.createElement('b'); b.textContent = t(a.title); li.appendChild(b);
            var side = document.createElement('span'); side.className = 'prog';
            if (when) side.textContent = when;
            else if (a.progress) { var pr = a.progress(p); side.textContent = fmt(Math.min(pr[0], pr[1])) + '/' + fmt(pr[1]); }
            li.appendChild(side);
            var small = document.createElement('small'); small.textContent = t(a.desc); li.appendChild(small);
            li.setAttribute('aria-label', t(when ? '{title}: {desc} — deblocată' : '{title}: {desc} — blocată',
                                            { title: t(a.title), desc: t(a.desc) }));
            list.appendChild(li);
        });
        $('#ach-count').textContent = done + ' / ' + ACHIEVEMENTS.length;
    }

    function openProfile() {
        renderProfile();
        showDialog('dlg-profile');
    }

    window.addEventListener('tornado:runend', function (e) {
        var outcome = e.detail.outcome | 0;
        var st = readStats();
        st.outcome = outcome;
        if (st.mode === DAILY) st.day = (state.run && state.run.day) || state.dailyDay || utcDay();
        // The leaderboard opens next on the board this run belongs to.
        lb.mode = MODES[st.mode];
        if (st.mode === DAILY) lb.day = st.day === utcDay(1) ? '1' : '0';
        else lb.difficulty = String(st.difficulty);
        state.lastEnd = st;
        var record = saveLocal(st);
        var unlocked = recordRun(st);
        releaseWakeLock();
        renderEnd(st, record);
        showDialog('dlg-end');
        showUnlocks(unlocked, false);     // after opening: shown in the dialog, no toast

        var canContinue = outcome === OUTCOME.VICTORY && st.mode === 0;
        var name = playerName();
        if (st.score <= 0) {
            setSubmitUi('hidden');
        } else if (state.run && state.run.submitted) {
            setSubmitUi('done', t('Scorul acestei runde a fost deja trimis.'));
        } else if (name && !canContinue) {
            submitScore(name);            // known player: submit straight away
        } else {
            setSubmitUi('ready', t(canContinue
                ? 'Trimite acum sau continuă în modul infinit și trimite scorul final.'
                : 'Alege un nume ca să apari în clasamentul global.'));
        }
        if (!canContinue && !name) setTimeout(function () { $('#end-name').focus(); }, 50);
    });

    function renderEnd(st, record) {
        var dlg = $('#dlg-end');
        var title, sub;
        if (st.outcome === OUTCOME.TIME_UP) { title = t('Timp expirat'); sub = st.mode === DAILY ? '' : t('Time Attack · 3 minute'); }
        else if (st.outcome === OUTCOME.VICTORY) { title = t('Victorie!'); sub = t('Toate cele 10 valuri au fost complete'); }
        else {
            title = 'Game over';
            sub = t(st.endless ? 'Mod infinit · valul {wave}' : 'Tornada s-a risipit la valul {wave}', { wave: st.wave });
        }
        dlg.classList.toggle('victory', st.outcome !== OUTCOME.GAME_OVER);
        dlg.classList.toggle('gameover', st.outcome === OUTCOME.GAME_OVER);
        $('#end-title').textContent = title;
        $('#end-sub').textContent = (sub ? sub + ' · ' : '') + boardLabel(st.mode, st.difficulty, st.day);
        $('#end-score').textContent = fmt(st.score);
        $('#end-record').hidden = !record;

        var pace = st.time > 0 ? Math.round(st.score / st.time) : st.score;
        var items = [
            ['Case', st.houses], ['Copaci', st.trees], ['Mașini', st.vehicles],
            ['Animale', st.animals], ['Păsări', st.birds], ['Altele', st.props],
            ['Combo max', '×' + st.maxCombo], ['Timp', fmtTime(st.time)],
            ['Ritm', t('{n} pct/s', { n: fmt(pace) })], ['Scară EF', 'EF' + (st.efScale | 0)]
        ];
        var grid = $('#end-stats');
        grid.textContent = '';
        items.forEach(function (it) {
            var box = document.createElement('div');
            var dt = document.createElement('dt'); dt.textContent = t(it[0]);
            var dd = document.createElement('dd'); dd.textContent = typeof it[1] === 'number' ? fmt(it[1]) : it[1];
            box.appendChild(dt); box.appendChild(dd); grid.appendChild(box);
        });
        $('#btn-endless').hidden = !(st.outcome === OUTCOME.VICTORY && st.mode === 0);
        $('#end-name').value = playerName();
    }

    function setSubmitUi(mode, msg, kind) {
        var form = $('#submit-form'), status = $('#submit-status'), btn = $('#btn-submit');
        form.hidden = mode === 'hidden';
        status.textContent = msg || '';
        status.className = 'hint' + (kind ? ' ' + kind : '');
        btn.disabled = mode === 'busy' || mode === 'done';
        $('#end-name').disabled = mode === 'busy' || mode === 'done';
        btn.textContent = t(mode === 'busy' ? 'Se trimite…' : (mode === 'done' ? 'Trimis' : 'Trimite'));
    }

    function submitScore(name) {
        var run = state.run, st = state.lastEnd;
        if (!st || st.score <= 0) return;
        if (name && !NAME_RE.test(name)) { setSubmitUi('ready', t('Doar litere, cifre, spațiu și . _ -'), 'err'); return; }
        if (!run) { setSubmitUi('ready', t('Clasamentul global nu este disponibil acum.'), 'err'); return; }
        setSubmitUi('busy', '');
        run.promise.then(function () {
            if (run.error === 'wrong day') throw { wrongDay: true };
            if (!run.id) throw { offline: true };
            return fetch(API + '/scores', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                credentials: 'same-origin',
                body: JSON.stringify({
                    run: run.id, name: name || 'ANONIM', player: playerKey(),
                    score: st.score, wave: st.wave,
                    stats: { houses: st.houses, trees: st.trees, props: st.props, animals: st.animals,
                             vehicles: st.vehicles, birds: st.birds, maxCombo: st.maxCombo, time: st.time }
                })
            });
        }).then(function (r) {
            return r.json().catch(function () { return {}; }).then(function (j) { return { status: r.status, body: j }; });
        }).then(function (res) {
            var err = (res.body && res.body.error) || '';
            if (res.status === 200) {
                run.submitted = true;
                if (name) setPlayerName(name);
                setSubmitUi('done', t('Trimis! Locul #{rank} în clasamentul {board}.',
                    { rank: res.body.rank, board: boardLabel(st.mode, st.difficulty, st.day) }), 'ok');
                scoresCache = {};
                var earned = ['global'];
                if (res.body.rank <= 10) earned.push('top10');
                if (st.mode === DAILY && res.body.rank <= 3) earned.push('daily_podium');
                unlockLater(earned);
            } else if (res.status === 409 && err === 'name taken') {
                setSubmitUi('ready', t('Numele este rezervat de alt jucător. Alege altul.'), 'err');
                $('#end-name').focus();
            } else if (res.status === 409) {
                run.submitted = true;
                setSubmitUi('done', t('Scorul acestei runde a fost deja trimis.'));
            } else if (res.status === 422 && err === 'name not allowed') {
                setSubmitUi('ready', t('Numele nu este permis. Alege altul.'), 'err');
                $('#end-name').focus();
            } else if (res.status === 422) {
                run.submitted = true;
                setSubmitUi('done', t('Scorul nu a putut fi validat de server.'), 'err');
            } else if (res.status === 403 && err === 'banned') {
                run.submitted = true;
                setSubmitUi('done', t('Acest nume sau dispozitiv a fost blocat în clasamentul global.'), 'err');
            } else if (res.status === 429) {
                setSubmitUi('ready', t('Prea multe încercări. Mai așteaptă puțin.'), 'err');
            } else if (res.status === 404) {
                setSubmitUi('done', t('Runda a expirat și nu mai poate fi trimisă.'), 'err');
            } else {
                setSubmitUi('ready', t('Serverul nu răspunde. Încearcă din nou.'), 'err');
            }
        }).catch(function (e) {
            if (e && e.wrongDay) {
                setSubmitUi('done', t('Ceasul dispozitivului nu se potrivește cu ziua provocării, așa că scorul nu poate fi trimis.'), 'err');
                return;
            }
            setSubmitUi(e && e.offline ? 'done' : 'ready',
                t(e && e.offline ? 'Ești offline: scorul a rămas salvat pe acest dispozitiv.'
                                 : 'Eroare de rețea. Încearcă din nou.'), 'err');
        });
    }

    $('#submit-form').addEventListener('submit', function (e) {
        e.preventDefault();
        submitScore(cleanNameInput($('#end-name')));
    });
    $('#end-name').addEventListener('input', function () { cleanNameInput(this); });
    $('#btn-again').addEventListener('click', function () { startRun(state.mode); });
    $('#btn-end-menu').addEventListener('click', backToMenu);
    $('#btn-endless').addEventListener('click', function () {
        var typed = cleanNameInput($('#end-name'));
        if (typed && NAME_RE.test(typed)) setPlayerName(typed);
        if (call('continue_endless')) {
            delete $('#dlg-end').dataset.autoPaused;
            closeDialog('dlg-end');
            setPaused(false);
            if (state.run && state.run.submitted) toast(t('Scorul a fost deja trimis; runda infinită e doar pentru distracție.'), 3500);
            else toast(t('Mod infinit! Scorul final se trimite la sfârșit.'), 2500);
        }
    });
    $('#btn-share').addEventListener('click', share);
    $('#btn-card').addEventListener('click', downloadScoreCard);

    function downloadScoreCard() {
        var st = state.lastEnd;
        if (!st) return;
        var W = 1200, H = 630;
        var c = document.createElement('canvas');
        c.width = W; c.height = H;
        var ctx = c.getContext('2d');
        if (!ctx) return;

        // Severe Weather Field Dossier background
        var bg = ctx.createRadialGradient(W * 0.78, H * 0.35, 30, W * 0.65, H * 0.5, W * 0.9);
        bg.addColorStop(0, '#22282d');
        bg.addColorStop(0.55, '#12161a');
        bg.addColorStop(1, '#090b0d');
        ctx.fillStyle = bg;
        ctx.fillRect(0, 0, W, H);

        // Top signal-amber warning rule
        ctx.fillStyle = '#e9a229';
        ctx.fillRect(0, 0, W, 8);

        // Doppler radar concentric rings motif on the right
        var rx = 980, ry = 315;
        ctx.strokeStyle = 'rgba(72, 199, 142, 0.16)';
        ctx.lineWidth = 2;
        [68, 134, 200].forEach(function (r) {
            ctx.beginPath(); ctx.arc(rx, ry, r, 0, Math.PI * 2); ctx.stroke();
        });
        ctx.beginPath();
        ctx.moveTo(rx - 210, ry); ctx.lineTo(rx + 210, ry);
        ctx.moveTo(rx, ry - 210); ctx.lineTo(rx, ry + 210);
        ctx.stroke();
        var sweep = ctx.createRadialGradient(rx, ry, 4, rx, ry, 200);
        sweep.addColorStop(0, 'rgba(233, 162, 41, 0.42)');
        sweep.addColorStop(1, 'rgba(72, 199, 142, 0)');
        ctx.fillStyle = sweep;
        ctx.beginPath(); ctx.moveTo(rx, ry); ctx.arc(rx, ry, 200, -1.1, -0.3); ctx.closePath(); ctx.fill();
        ctx.fillStyle = '#f6ba49';
        ctx.beginPath(); ctx.arc(rx, ry, 10, 0, Math.PI * 2); ctx.fill();

        // Header brand + board
        ctx.fillStyle = '#f6ba49';
        ctx.font = '700 24px ui-monospace, Menlo, Consolas, monospace';
        ctx.fillText((t('Tornada 3D') + ' · ' + boardLabel(st.mode, st.difficulty, st.day)).toUpperCase(), 72, 82);

        // Player name + score
        var who = cleanNameInput($('#end-name')) || playerName() || t('ANONIM');
        ctx.fillStyle = '#9ba4aa';
        ctx.font = '600 24px system-ui, -apple-system, sans-serif';
        ctx.fillText(who, 72, 128);

        ctx.fillStyle = '#f3efe6';
        ctx.font = '800 98px ui-monospace, Menlo, Consolas, monospace';
        ctx.fillText(fmt(st.score) + ' ' + t('puncte'), 72, 232);

        // Stats grid (2 rows x 4 columns)
        var pace = st.time > 0 ? Math.round(st.score / st.time) : st.score;
        var cells = [
            [t('Case'), fmt(st.houses)], [t('Copaci'), fmt(st.trees)],
            [t('Mașini'), fmt(st.vehicles)], [t('Animale'), fmt(st.animals)],
            [t('Combo max'), '×' + st.maxCombo], [t('Timp'), fmtTime(st.time)],
            [t('Ritm'), t('{n} pct/s', { n: fmt(pace) })], [t('Scară EF'), 'EF' + (st.efScale | 0)]
        ];
        cells.forEach(function (cell, i) {
            var col = i % 4, row = (i / 4) | 0;
            var x = 72 + col * 184, y = 286 + row * 108;
            ctx.fillStyle = 'rgba(243, 239, 230, 0.045)';
            ctx.strokeStyle = 'rgba(235, 228, 214, 0.18)';
            ctx.lineWidth = 1.5;
            ctx.beginPath();
            if (ctx.roundRect) ctx.roundRect(x, y, 168, 90, 6);
            else ctx.rect(x, y, 168, 90);
            ctx.fill();
            ctx.stroke();

            ctx.fillStyle = '#9ba4aa';
            ctx.font = '700 16px ui-monospace, Menlo, Consolas, monospace';
            ctx.fillText(cell[0].toUpperCase(), x + 14, y + 30);
            ctx.fillStyle = '#f3efe6';
            ctx.font = '700 28px ui-monospace, Menlo, Consolas, monospace';
            ctx.fillText(String(cell[1]), x + 14, y + 70);
        });

        ctx.fillStyle = '#e9a229';
        ctx.font = '700 22px ui-monospace, Menlo, Consolas, monospace';
        ctx.fillText('tornado.micutu.com', 72, 574);

        var a = document.createElement('a');
        a.download = 'tornada3d-' + (st.score | 0) + '.png';
        a.href = c.toDataURL('image/png');
        document.body.appendChild(a);
        a.click();
        document.body.removeChild(a);
        toast(t('Cardul cu scorul a fost salvat'));
    }

    function boardLabel(mode, diff, day) {
        if (mode === DAILY) return t(MODE_LABELS[mode]) + ' · ' + fmtDay(day || utcDay());
        return t(MODE_LABELS[mode]) + ' · ' + t(DIFF_LABELS[diff]);
    }

    function share() {
        var st = state.lastEnd;
        var score = st ? st.score : stat(STAT.SCORE);
        var mode = st ? st.mode : state.mode;
        var diff = st ? st.difficulty : settings.difficulty;
        var text = mode === DAILY
            ? t('Am făcut {score} puncte la provocarea zilei din Tornada 3D ({date}). Poți mai mult?',
                { score: fmt(score), date: fmtDay((st && st.day) || utcDay()) })
            : t('Am făcut {score} puncte în Tornada 3D ({mode}, {diff}). Poți mai mult?',
                { score: fmt(score), mode: t(MODE_LABELS[mode]), diff: t(DIFF_LABELS[diff]) });
        var url = location.origin + '/';
        if (navigator.share) {
            navigator.share({ title: t('Tornada 3D'), text: text, url: url }).catch(function () {});
        } else if (navigator.clipboard && navigator.clipboard.writeText) {
            navigator.clipboard.writeText(text + ' ' + url)
                .then(function () { toast(t('Copiat în clipboard')); })
                .catch(function () { toast(t('Nu am putut copia textul')); });
        }
    }

    // ── Leaderboard dialog ────────────────────────────────────────────
    var lb = { tab: 'global', mode: 'classic', difficulty: String(settings.difficulty), period: 'all', day: '0' };
    var scoresCache = {};

    function setSegmented(group, value) {
        $all('button', group).forEach(function (b) {
            b.setAttribute('aria-checked', String(b.dataset.value === String(value)));
            b.tabIndex = b.dataset.value === String(value) ? 0 : -1;
        });
    }
    // Arrow keys move within a radio group (WAI-ARIA radio pattern)
    $all('[role="radiogroup"]').forEach(function (group) {
        group.addEventListener('keydown', function (e) {
            if (['ArrowLeft', 'ArrowRight', 'ArrowUp', 'ArrowDown'].indexOf(e.key) < 0) return;
            var btns = $all('button', group);
            var i = btns.indexOf(document.activeElement);
            if (i < 0) return;
            e.preventDefault();
            var next = btns[(i + (e.key === 'ArrowRight' || e.key === 'ArrowDown' ? 1 : btns.length - 1)) % btns.length];
            next.focus();
            next.click();
        });
    });

    function renderRows(rows, highlight) {
        var body = $('#scores-body');
        body.textContent = '';
        rows.forEach(function (r, i) {
            var tr = document.createElement('tr');
            if (highlight && r.name && r.name.toLowerCase() === highlight.toLowerCase()) tr.className = 'me';
            var name = r.name === 'ANONIM' ? t('ANONIM') : (r.name || '—');   // server's placeholder name
            [r.rank || i + 1, name, fmt(r.score), r.wave, r.date || ''].forEach(function (v, c) {
                var td = document.createElement('td');
                td.textContent = v;
                if (c === 2) td.className = 'num';
                if (c === 3) td.className = 'num wave';
                if (c === 4) td.className = 'date';
                tr.appendChild(td);
            });
            body.appendChild(tr);
        });
    }

    function loadScores() {
        var status = $('#scores-status');
        var me = playerName();
        var daily = lb.mode === 'daily';
        var day = utcDay(+lb.day);
        $('#scores-panel').setAttribute('aria-labelledby', lb.tab === 'global' ? 'tab-global' : 'tab-local');
        $('[data-filter="period"]').hidden = lb.tab !== 'global' || daily;
        $('[data-filter="difficulty"]').hidden = daily;
        $('[data-filter="day"]').hidden = !daily;
        $('table.scores').classList.toggle('timed', lb.mode !== 'classic');
        if (lb.tab === 'local') {
            var list = store.get(KEYS.scores, []);
            if (!Array.isArray(list)) list = [];
            var rows = list.filter(function (x) {
                if (daily) return x.mode === DAILY && x.day === day;
                return MODES[x.mode || 0] === lb.mode && String(x.difficulty == null ? 1 : x.difficulty) === lb.difficulty;
            }).slice(0, 10).map(function (x, i) {
                return { rank: i + 1, name: me || t('Tu'), score: x.score, wave: x.wave, date: x.date };
            });
            renderRows(rows, null);
            status.textContent = rows.length ? '' : t('Niciun scor pe acest dispozitiv pentru filtrul ales.');
            return;
        }
        var key = daily ? 'daily|' + day : [lb.mode, lb.difficulty, lb.period].join('|');
        var url = daily ? API + '/scores?mode=daily&day=' + day + '&limit=25'
                        : API + '/scores?mode=' + lb.mode + '&difficulty=' + lb.difficulty + '&period=' + lb.period + '&limit=25';
        var cached = scoresCache[key];
        if (cached && Date.now() - cached.at < 15000) {
            renderRows(cached.rows, me);
            status.textContent = cached.rows.length ? '' : t('Încă nu există scoruri aici. Fii primul!');
            return;
        }
        renderRows([], null);
        status.textContent = t('Se încarcă…');
        fetch(url, { credentials: 'same-origin' })
            .then(function (r) { if (!r.ok) throw r.status; return r.json(); })
            .then(function (j) {
                var rows = (j && Array.isArray(j.scores)) ? j.scores : [];
                scoresCache[key] = { at: Date.now(), rows: rows };
                if (url !== currentUrl()) return;            // filters changed meanwhile
                renderRows(rows, me);
                status.textContent = rows.length ? '' : t('Încă nu există scoruri aici. Fii primul!');
            })
            .catch(function () { status.textContent = t('Clasamentul nu este disponibil momentan.'); });
    }

    function currentUrl() {
        return lb.mode === 'daily' ? API + '/scores?mode=daily&day=' + utcDay(+lb.day) + '&limit=25'
            : API + '/scores?mode=' + lb.mode + '&difficulty=' + lb.difficulty + '&period=' + lb.period + '&limit=25';
    }

    function openScores() {
        setSegmented($('[data-filter="mode"]'), lb.mode);
        setSegmented($('[data-filter="difficulty"]'), lb.difficulty);
        setSegmented($('[data-filter="period"]'), lb.period);
        setSegmented($('[data-filter="day"]'), lb.day);
        showDialog('dlg-scores');
        loadScores();
    }
    $all('[data-filter]').forEach(function (group) {
        group.addEventListener('click', function (e) {
            var b = e.target.closest('button');
            if (!b) return;
            lb[group.dataset.filter] = b.dataset.value;
            setSegmented(group, b.dataset.value);
            loadScores();
        });
    });
    [['#tab-global', 'global'], ['#tab-local', 'local']].forEach(function (t) {
        $(t[0]).addEventListener('click', function () {
            lb.tab = t[1];
            $('#tab-global').setAttribute('aria-selected', String(t[1] === 'global'));
            $('#tab-local').setAttribute('aria-selected', String(t[1] === 'local'));
            loadScores();
        });
    });

    function loadGlobalStats() {
        fetch(API + '/stats', { credentials: 'same-origin' })
            .then(function (r) { if (!r.ok) throw r.status; return r.json(); })
            .then(function (s) { if (s) { state.globalStats = s; renderGlobalStats(); } })
            .catch(function () { /* offline: leave it empty */ });
    }
    function renderGlobalStats() {
        var s = state.globalStats;
        if (!s) return;
        var el = $('#global-stats');
        if (!s.scores) { el.textContent = t('Clasamentul global e gol — primul scor trimis ia locul 1.'); return; }
        var parts = [];
        if (s.houses) parts.push(t('{n} case', { n: fmt(s.houses) }));
        if (s.vehicles) parts.push(t('{n} mașini', { n: fmt(s.vehicles) }));
        if (s.animals) parts.push(t('{n} animale', { n: fmt(s.animals) }));
        el.textContent = parts.length
            ? t('Jucătorii au distrus deja {list}. Record: {best} puncte.', { list: parts.join(', '), best: fmt(s.best) })
            : t('Record global: {best} puncte.', { best: fmt(s.best) });
    }

    // ── Settings dialog ───────────────────────────────────────────────
    function syncSettingsUi() {
        $all('[data-setting="quality"]').forEach(function (g) { setSegmented(g, settings.quality); });
        $all('[data-setting="difficulty"]').forEach(function (g) { setSegmented(g, settings.difficulty); });
        $all('[data-setting="lang"]').forEach(function (g) { setSegmented(g, settings.lang); });
        $('#set-volume').value = Math.round(settings.volume * 100);
        $('#volume-out').textContent = Math.round(settings.volume * 100) + '%';
        $('#set-sound').checked = !settings.muted;
        $('#set-haptics').checked = settings.haptics;
        $('#set-haptics').closest('.toggle').hidden = !navigator.vibrate;
        $('#set-camera-follow').checked = settings.cameraFollow;
        $('#set-motion').checked = settings.reducedMotion;
        $('#set-fps').checked = settings.fps;
        $('#set-name').value = playerName();
        $('#profile-code').value = playerKey();
        renderSkins();
    }
    $all('[data-setting]').forEach(function (group) {
        group.addEventListener('click', function (e) {
            var b = e.target.closest('button');
            if (!b) return;
            var key = group.dataset.setting;
            var v = key === 'lang' || b.dataset.value === 'auto' ? b.dataset.value : +b.dataset.value;
            if (settings[key] === v) return;
            settings[key] = v;
            saveSettings();
            if (key === 'lang') applyLanguage();
            if (key === 'quality') { state.autoQuality = null; applyQuality(); }
            if (key === 'difficulty') {
                call('set_difficulty', v);
                lb.difficulty = String(v);
                if (runActive() || state.paused) toast(t('Dificultatea se aplică de la următoarea rundă'));
            }
            syncSettingsUi();
        });
    });
    $('#set-volume').addEventListener('input', function () {
        settings.volume = clamp(this.value / 100, 0, 1);
        if (settings.volume > 0) settings.muted = false;
        applyAudio(true); syncSettingsUi(); saveSettings();
    });
    $('#set-sound').addEventListener('change', function () { settings.muted = !this.checked; applyAudio(true); saveSettings(); });
    $('#set-haptics').addEventListener('change', function () { settings.haptics = this.checked; saveSettings(); });
    $('#set-camera-follow').addEventListener('change', function () {
        settings.cameraFollow = this.checked;
        call('set_camera_follow', this.checked ? 1 : 0);
        saveSettings();
    });
    function toggleCameraFollow() {
        settings.cameraFollow = !settings.cameraFollow;
        call('set_camera_follow', settings.cameraFollow ? 1 : 0);
        saveSettings();
        syncSettingsUi();
        toast(t(settings.cameraFollow ? 'Cameră automată activată' : 'Cameră automată dezactivată'));
    }
    var achFilterBox = $('[data-ach-filter]');
    if (achFilterBox) {
        achFilterBox.addEventListener('click', function (e) {
            var b = e.target.closest('button');
            if (!b) return;
            achFilter = b.dataset.value;
            setSegmented(achFilterBox, achFilter);
            renderProfile();
        });
    }
    $('#set-motion').addEventListener('change', function () {
        settings.reducedMotion = this.checked;
        call('set_reduced_motion', this.checked ? 1 : 0);
        saveSettings();
    });
    $('#set-fps').addEventListener('change', function () { settings.fps = this.checked; $('#fps').hidden = !this.checked; saveSettings(); });
    $('#set-name').addEventListener('input', function () { setPlayerName(cleanNameInput(this)); });
    $('#btn-copy-profile').addEventListener('click', function () {
        var code = playerKey();
        if (navigator.clipboard && navigator.clipboard.writeText) {
            navigator.clipboard.writeText(code).then(function () { toast(t('Cod copiat')); }, function () { $('#profile-code').select(); });
        } else { $('#profile-code').select(); }
    });
    $('#btn-import-profile').addEventListener('click', function () {
        var v = $('#profile-import').value.trim();
        if (!/^[A-Za-z0-9_-]{22,64}$/.test(v)) { toast(t('Cod de profil invalid')); return; }
        store.set(KEYS.player, v);
        $('#profile-import').value = '';
        syncSettingsUi();
        toast(t('Profil importat'));
    });
    $('#btn-clear-data').addEventListener('click', function () {
        if (!confirm(t('Ștergi scorurile locale, statisticile, realizările și setările de pe acest dispozitiv? Codul de profil (numele rezervat) rămâne.'))) return;
        [KEYS.settings, KEYS.scores, KEYS.tutorial, KEYS.profile].forEach(store.remove);
        Object.keys(defaults).forEach(function (k) { settings[k] = defaults[k]; });
        applyAll();
        toast(t('Datele locale au fost șterse'));
    });
    $('#btn-lang').addEventListener('click', function () {
        settings.lang = lang === 'en' ? 'ro' : 'en';
        saveSettings();
        applyLanguage();
        syncSettingsUi();
    });
    function toggleMute() { settings.muted = !settings.muted; applyAudio(true); saveSettings(); syncSettingsUi(); }

    // ── Buttons ───────────────────────────────────────────────────────
    $('#btn-play').addEventListener('click', function () { startRun(0); });
    $('#btn-timeattack').addEventListener('click', function () { startRun(1); });
    $('#btn-daily').addEventListener('click', function () { startRun(DAILY); });
    $('#btn-scores').addEventListener('click', openScores);
    $('#btn-profile').addEventListener('click', openProfile);
    $('#btn-hud-scores').addEventListener('click', openScores);
    $('#btn-help').addEventListener('click', function () { showDialog('dlg-help'); });
    $('#btn-settings').addEventListener('click', function () { syncSettingsUi(); showDialog('dlg-settings'); });
    $('#btn-hud-settings').addEventListener('click', function () { syncSettingsUi(); showDialog('dlg-settings'); });
    $('#btn-pause').addEventListener('click', togglePause);
    $('#btn-camera').addEventListener('click', function () { call('snap_camera_to_tornado'); });
    $('#btn-sound').addEventListener('click', toggleMute);
    $('#btn-fullscreen').addEventListener('click', toggleFullscreen);
    $('#btn-resume').addEventListener('click', resume);
    $('#btn-restart').addEventListener('click', function () { startRun(state.mode); });
    $('#btn-pause-settings').addEventListener('click', function () { syncSettingsUi(); showDialog('dlg-settings'); });
    $('#btn-pause-help').addEventListener('click', function () { showDialog('dlg-help'); });
    $('#btn-pause-menu').addEventListener('click', backToMenu);
    $('#btn-reload').addEventListener('click', function () { location.reload(); });

    // ── Touch controls ────────────────────────────────────────────────
    function initTouch() {
        if (!IS_TOUCH) return;
        document.body.classList.add('touch');
        var layer = $('#touch-layer');
        var base = $('#joy-base'), knob = $('#joy-knob'), dot = $('#look-dot');
        var R = 56;
        var move = null, look = null, lastRightTap = 0;
        function pos(t) { var r = layer.getBoundingClientRect(); return { x: t.clientX - r.left, y: t.clientY - r.top }; }
        function place(el, p) { el.style.left = p.x + 'px'; el.style.top = p.y + 'px'; el.style.display = 'block'; }
        function aim(p) {
            call('touch_set_cursor', (p.x / layer.clientWidth) * 2 - 1, -((p.y / layer.clientHeight) * 2 - 1));
        }
        layer.addEventListener('touchstart', function (e) {
            e.preventDefault();
            for (var i = 0; i < e.changedTouches.length; i++) {
                var t = e.changedTouches[i], p = pos(t);
                if (p.x < layer.clientWidth / 2 && move === null) {
                    move = { id: t.identifier, o: p };
                    place(base, p); place(knob, p);
                } else if (p.x >= layer.clientWidth / 2 && look === null) {
                    var now = Date.now();
                    if (now - lastRightTap < 280) call('snap_camera_to_tornado');
                    lastRightTap = now;
                    look = { id: t.identifier, last: p };
                    place(dot, p);
                    call('touch_set_look', 0, 0, 1);
                    aim(p);
                }
            }
        }, { passive: false });
        layer.addEventListener('touchmove', function (e) {
            e.preventDefault();
            for (var i = 0; i < e.changedTouches.length; i++) {
                var t = e.changedTouches[i], p = pos(t);
                if (move && t.identifier === move.id) {
                    var dx = p.x - move.o.x, dy = p.y - move.o.y;
                    var d = Math.sqrt(dx * dx + dy * dy), k = d > R ? R / d : 1;
                    call('touch_set_move', dx * k / R, -dy * k / R);
                    place(knob, { x: move.o.x + dx * k, y: move.o.y + dy * k });
                }
                if (look && t.identifier === look.id) {
                    call('touch_set_look', p.x - look.last.x, look.last.y - p.y, 1);
                    look.last = p;
                    place(dot, p);
                    aim(p);
                }
            }
        }, { passive: false });
        function end(e) {
            for (var i = 0; i < e.changedTouches.length; i++) {
                var t = e.changedTouches[i];
                if (move && t.identifier === move.id) {
                    move = null; call('touch_set_move', 0, 0);
                    base.style.display = knob.style.display = 'none';
                }
                if (look && t.identifier === look.id) {
                    look = null; call('touch_set_look', 0, 0, 0);
                    dot.style.display = 'none';
                }
            }
        }
        layer.addEventListener('touchend', end, { passive: false });
        layer.addEventListener('touchcancel', end, { passive: false });
        // iOS Safari pinch-zoom gestures on the game area
        document.addEventListener('gesturestart', function (e) { if (stage.contains(e.target)) e.preventDefault(); });
    }

    // ── Per-frame page loop: gamepad, FPS meter, auto quality ─────────
    var pad = { cursor: [0, 0], moving: false, looking: false, start: false, a: false };
    var perf = { frames: 0, t0: 0, low: 0, shown: 0 };
    function axis(v) { return Math.abs(v) < 0.15 ? 0 : v; }

    function pollGamepad(dt) {
        var pads = navigator.getGamepads ? navigator.getGamepads() : [];
        var gp = null;
        for (var i = 0; i < pads.length; i++) if (pads[i] && pads[i].connected) { gp = pads[i]; break; }
        if (!gp) return;
        var b = gp.buttons;
        var startDown = !!(b[9] && b[9].pressed);
        if (startDown && !pad.start && state.inRun) togglePause();
        pad.start = startDown;
        var aDown = !!(b[0] && b[0].pressed);
        if (aDown && !pad.a) {
            if (!state.inRun && state.ready && !openDialog()) startRun(0);
            else if ($('#dlg-end').open) startRun(state.mode);
        }
        pad.a = aDown;
        if (!runActive() || state.paused) return;

        var mx = axis(gp.axes[0] || 0), my = axis(gp.axes[1] || 0);
        if (mx || my) { call('touch_set_move', mx, -my); pad.moving = true; }
        else if (pad.moving) { call('touch_set_move', 0, 0); pad.moving = false; }

        var cx = axis(gp.axes[2] || 0), cy = axis(gp.axes[3] || 0);
        if (cx || cy) {
            pad.cursor[0] = clamp(pad.cursor[0] + cx * dt * 1.4, -1, 1);
            pad.cursor[1] = clamp(pad.cursor[1] - cy * dt * 1.4, -1, 1);
            call('touch_set_cursor', pad.cursor[0], pad.cursor[1]);
        }
        var turn = ((b[5] && b[5].pressed) ? 1 : 0) - ((b[4] && b[4].pressed) ? 1 : 0);
        if (turn) { call('touch_set_look', turn * 600 * dt, 0, 1); pad.looking = true; }
        else if (pad.looking) { call('touch_set_look', 0, 0, 0); pad.looking = false; }
    }

    // ── Storm-Telemetry HTML/SVG HUD & Live Doppler Weather Radar ─────
    var hudState = { lastUpdate: 0, lastRadar: 0, puHtml: '' };
    var radarCanvas = $('#radar-canvas');
    var radarCtx = radarCanvas ? radarCanvas.getContext('2d') : null;

    function sectorNameForWave(waveNum) {
        if (waveNum <= 1) return t(SECTORS[0]);
        if (waveNum <= SECTORS.length) return t(SECTORS[waveNum - 1]);
        return t(SECTORS[5 + ((waveNum - 1) % 5)]);
    }

    function updateStormHud(ts) {
        if (!state.inRun || !state.ready) return;
        if (ts - hudState.lastUpdate < 55) return; // ~18 Hz DOM updates (silky, zero jank)
        hudState.lastUpdate = ts;

        var p = phase();
        var score = stat(STAT.SCORE);
        var houses = stat(STAT.HOUSES), trees = stat(STAT.TREES), props = stat(STAT.PROPS);
        var scaleX10 = stat(STAT.TORNADO_X10);
        var ef = clamp(stat(STAT.EF_SCALE), 0, 5);
        var combo = stat(STAT.COMBO_COUNT);
        var comboMultX10 = stat(STAT.COMBO_MULT_X10);
        var waveNum = Math.max(1, stat(STAT.WAVE));
        var waveDest = stat(STAT.WAVE_DESTROYED);
        var waveTgt = Math.max(1, stat(STAT.WAVE_TARGET));
        var mode = stat(STAT.MODE);
        var endless = stat(STAT.ENDLESS) !== 0;
        var fadePct = stat(STAT.FADE_PCT);
        var distM = stat(STAT.TOR_DIST_M);
        var bearing = stat(STAT.TOR_BEARING_DEG);
        var puMask = stat(STAT.PU_MASK);

        $('#hud-score').textContent = fmt(score);

        var comboEl = $('#hud-combo');
        if (combo > 0) {
            comboEl.hidden = false;
            comboEl.textContent = '×' + combo + ' · ' + (comboMultX10 / 10).toFixed(1) + '×';
        } else {
            comboEl.hidden = true;
        }

        $('#hud-counts').textContent = t('Case {h} · Copaci {tr} · Alte {o}', { h: houses, tr: trees, o: props });
        $('#hud-scale').textContent = t('Vârtej ×{s}', { s: (scaleX10 / 10).toFixed(1) });
        var scaleFrac = clamp(((scaleX10 / 10) - 0.4) / 2.6, 0.04, 1);
        $('#hud-scale-bar').style.width = Math.round(scaleFrac * 100) + '%';

        var fadeEl = $('#hud-fading');
        if (p === PHASE.PLAYING && fadePct > 4) {
            fadeEl.hidden = false;
            fadeEl.textContent = t('Tornada slăbește ({p}%)', { p: fadePct });
        } else {
            fadeEl.hidden = true;
        }

        // Active power-ups chips
        var puParts = [];
        if (puMask) {
            for (var i = 0; i < POWERUP_NAMES.length; i++) {
                if (puMask & (1 << i)) {
                    var rem = call('get_powerup_remaining', i) | 0;
                    if (rem > 0) puParts.push(t(POWERUP_NAMES[i]) + ' ' + (rem / 10).toFixed(1) + 's');
                }
            }
        }
        var puSig = puParts.join('|');
        if (puSig !== hudState.puHtml) {
            hudState.puHtml = puSig;
            var puBox = $('#hud-powerups');
            puBox.textContent = '';
            puParts.forEach(function (txt) {
                var span = document.createElement('span');
                span.className = 'pu-chip';
                span.textContent = txt;
                puBox.appendChild(span);
            });
        }

        // Compass bearing + distance
        $('#hud-needle').style.transform = 'rotate(' + bearing + 'deg)';
        $('#hud-dist').textContent = distM + 'm';

        // Top-right EF rating + sector / wave progress or Time Attack clock
        var efEl = $('#hud-ef');
        efEl.textContent = t('EF{n}', { n: ef });
        efEl.dataset.ef = String(ef);

        if (mode === 1 || mode === DAILY) {
            var remSec = Math.ceil(stat(STAT.TA_REMAINING_X10) / 10);
            $('#hud-wave').textContent = fmtTime(remSec);
            $('#hud-sector').textContent = t(mode === DAILY ? 'Provocarea zilei' : 'Time Attack');
            var tFrac = clamp(remSec / 180, 0, 1);
            $('#hud-prog-bar').style.width = Math.round(tFrac * 100) + '%';
            $('#hud-prog-text').textContent = Math.round(tFrac * 100) + '%';
        } else {
            $('#hud-wave').textContent = endless
                ? t('Val {w} · Infinit', { w: waveNum })
                : t('Val {w}/10', { w: waveNum });
            $('#hud-sector').textContent = sectorNameForWave(waveNum);
            var wFrac = clamp(waveDest / waveTgt, 0, 1);
            $('#hud-prog-bar').style.width = Math.round(wFrac * 100) + '%';
            $('#hud-prog-text').textContent = waveDest + '/' + waveTgt;
        }

        // Wave / sector entrance banner
        var banner = $('#wave-banner');
        if (p === PHASE.ANNOUNCE) {
            banner.hidden = false;
            var pct = stat(STAT.ANNOUNCE_PCT);
            var alpha = pct > 80 ? clamp((100 - pct) / 20, 0, 1) : clamp(pct / 12, 0.2, 1);
            banner.style.opacity = String(alpha);
            var wbEf = $('#wb-ef');
            wbEf.textContent = t('EF{n}', { n: ef });
            wbEf.dataset.ef = String(ef);
            if (mode === 1 || mode === DAILY) {
                $('#wb-kicker').textContent = t(mode === DAILY ? 'Provocarea zilei' : 'Time Attack');
                $('#wb-title').textContent = t('3 minute · scor maxim');
                $('#wb-sub').textContent = t('Distruge cât mai mult');
            } else {
                $('#wb-kicker').textContent = t('Valul {w}', { w: waveNum });
                $('#wb-title').textContent = sectorNameForWave(waveNum);
                $('#wb-sub').textContent = t('Distruge {n} obiecte', { n: waveTgt });
            }
        } else {
            banner.hidden = true;
        }
    }

    function drawDopplerRadar(ts) {
        if (!state.inRun || !state.ready || !radarCtx) return;
        if (ts - hudState.lastRadar < 36) return; // ~28 Hz radar sweep
        hudState.lastRadar = ts;

        var ctx = radarCtx;
        var W = radarCanvas.width, H = radarCanvas.height;
        var cx = W * 0.5, cy = H * 0.5, R = W * 0.46;

        ctx.clearRect(0, 0, W, H);
        ctx.save();
        ctx.beginPath();
        ctx.arc(cx, cy, R, 0, Math.PI * 2);
        ctx.clip();

        // Dark meteorological phosphor background
        var g = ctx.createRadialGradient(cx, cy, 4, cx, cy, R);
        g.addColorStop(0, '#0f1c17');
        g.addColorStop(1, '#070b0a');
        ctx.fillStyle = g;
        ctx.fillRect(0, 0, W, H);

        // Camera forward FOV cone
        ctx.fillStyle = 'rgba(72, 199, 142, 0.08)';
        ctx.beginPath();
        ctx.moveTo(cx, cy);
        ctx.arc(cx, cy, R, -Math.PI * 0.5 - 0.44, -Math.PI * 0.5 + 0.44);
        ctx.closePath();
        ctx.fill();

        // Range rings & crosshairs
        ctx.strokeStyle = 'rgba(72, 199, 142, 0.19)';
        ctx.lineWidth = 1.2;
        [0.33, 0.66, 0.99].forEach(function (f) {
            ctx.beginPath(); ctx.arc(cx, cy, R * f, 0, Math.PI * 2); ctx.stroke();
        });
        ctx.beginPath();
        ctx.moveTo(cx - R, cy); ctx.lineTo(cx + R, cy);
        ctx.moveTo(cx, cy - R); ctx.lineTo(cx, cy + R);
        ctx.stroke();

        // Rotating Doppler sweep beam (paused when reduced motion is enabled)
        if (!settings.reducedMotion) {
            var ang = (ts * 0.0022) % (Math.PI * 2);
            ctx.fillStyle = 'rgba(72, 199, 142, 0.14)';
            ctx.beginPath();
            ctx.moveTo(cx, cy);
            ctx.arc(cx, cy, R, ang - 0.55, ang);
            ctx.closePath();
            ctx.fill();
            ctx.strokeStyle = 'rgba(72, 199, 142, 0.55)';
            ctx.lineWidth = 1.6;
            ctx.beginPath();
            ctx.moveTo(cx, cy);
            ctx.lineTo(cx + Math.cos(ang) * R, cy + Math.sin(ang) * R);
            ctx.stroke();
        }

        // Plot live world targets from WASM radar snapshot
        var count = call('get_radar_snapshot', 0, 180) | 0;
        var getVal = M('get_radar_val');
        if (count > 0 && getVal) {
            for (var i = 0; i < count; i++) {
                var nx = getVal(i * 3);
                var ny = getVal(i * 3 + 1);
                var kind = getVal(i * 3 + 2) | 0;
                var px = cx + nx * R;
                var py = cy - ny * R;
                if (kind === 5) {
                    // Tornado swath trail
                    ctx.fillStyle = 'rgba(233, 162, 41, 0.25)';
                    ctx.fillRect(px - 2, py - 2, 4, 4);
                } else if (kind === 1) {
                    // Houses / barns
                    ctx.fillStyle = 'rgba(224, 108, 84, 0.85)';
                    ctx.fillRect(px - 2.2, py - 2.2, 4.4, 4.4);
                } else if (kind === 2) {
                    // Signature Landmark (Silo / Water Tower) — bright gold diamond!
                    ctx.fillStyle = '#f6ba49';
                    ctx.beginPath();
                    ctx.moveTo(px, py - 5); ctx.lineTo(px + 5, py);
                    ctx.lineTo(px, py + 5); ctx.lineTo(px - 5, py);
                    ctx.closePath(); ctx.fill();
                } else if (kind === 3) {
                    // Vehicles
                    ctx.fillStyle = '#7bb4f0';
                    ctx.beginPath(); ctx.arc(px, py, 2.5, 0, Math.PI * 2); ctx.fill();
                } else if (kind === 4) {
                    // Power-ups
                    ctx.fillStyle = '#5ee8b7';
                    ctx.beginPath(); ctx.arc(px, py, 3.6, 0, Math.PI * 2); ctx.fill();
                } else if (kind === 6) {
                    // Active Tornado Vortex Core!
                    ctx.strokeStyle = 'rgba(246, 186, 73, 0.9)';
                    ctx.lineWidth = 2.2;
                    ctx.beginPath(); ctx.arc(px, py, 8.5, 0, Math.PI * 2); ctx.stroke();
                    ctx.fillStyle = '#fff5dc';
                    ctx.beginPath(); ctx.arc(px, py, 3.8, 0, Math.PI * 2); ctx.fill();
                }
            }
        }

        // Camera origin center dot
        ctx.fillStyle = '#48c78e';
        ctx.beginPath(); ctx.arc(cx, cy, 3.5, 0, Math.PI * 2); ctx.fill();
        ctx.restore();
    }

    function pageLoop(ts) {
        requestAnimationFrame(pageLoop);
        if (!state.ready) return;
        var dt = perf.last ? Math.min(0.1, (ts - perf.last) / 1000) : 0.016;
        perf.last = ts;
        if (state.gamepad) pollGamepad(dt);
        if (state.inRun) {
            updateStormHud(ts);
            drawDopplerRadar(ts);
        }

        if (!perf.t0) perf.t0 = ts;
        perf.frames++;
        var span = ts - perf.t0;
        if (span >= 1000) {
            var fps = perf.frames * 1000 / span;
            perf.frames = 0; perf.t0 = ts;
            if (settings.fps) $('#fps').textContent = Math.round(fps) + ' FPS · ' + t(['Scăzută', 'Medie', 'Ridicată'][state.quality]);
            // Auto quality: step down after ~4 s of sustained low frame rate.
            if (settings.quality === 'auto' && phase() === PHASE.PLAYING && !state.paused && !document.hidden) {
                perf.low = fps < 28 ? perf.low + 1 : 0;
                if (perf.low >= 4 && state.quality > 0) {
                    perf.low = 0;
                    state.autoQuality = state.quality - 1;
                    applyQuality();
                    toast(t('Calitate redusă automat pentru un joc mai fluid'));
                }
            }
        }
    }

    window.addEventListener('gamepadconnected', function () {
        state.gamepad = true;
        toast(t('Gamepad conectat'));
    });

    // ── Loading the game ──────────────────────────────────────────────
    var build = { build: 'dev', js: 'tornado.js', wasm: 'tornado.wasm', data: 'tornado.data' };
    try { build = JSON.parse($('#build-info').textContent); } catch (e) { /* defaults */ }
    function renderBuildLabel() {
        if (build.build && build.build !== 'dev') $('#build-label').textContent = t('versiunea {v}', { v: build.build });
    }

    // title/text are Romanian keys; a raw browser message is passed as text.
    function showError(title, text) {
        $('#error-title').textContent = t(title);
        $('#error-text').textContent = t(text);
        $('#screen-error').hidden = false;
        $('#screen-start').hidden = true;
    }

    function setProgress(frac, text, vars) {
        $('#load-bar').style.width = Math.round(clamp(frac, 0.04, 1) * 100) + '%';
        if (text) { state.loadText = [text, vars]; $('#load-text').textContent = t(text, vars); }
    }

    // Applies the language setting to the page, the game and the parts of
    // the UI this file has already drawn.
    function applyLanguage() {
        var next = wantedLang();
        var changed = next !== lang;
        lang = next;
        NUM = new Intl.NumberFormat(lang === 'en' ? 'en-US' : 'ro-RO');
        root.lang = lang;
        document.title = t(PAGE_TITLE);
        translatePage();
        syncHudLabels();
        var other = lang === 'en' ? 'ro' : 'en';
        $('#btn-lang').textContent = other === 'en' ? 'English' : 'Română';
        $('#btn-lang').lang = other;
        call('set_language', lang === 'en' ? 1 : 0);
        if (!changed) return;
        renderGlobalStats();
        renderBuildLabel();
        renderDailyButton();
        if (state.loadText && !state.ready) $('#load-text').textContent = t(state.loadText[0], state.loadText[1]);
        renderSkins();
        if ($('#dlg-profile').open) renderProfile();
        if ($('#dlg-scores').open) loadScores();
    }

    function onReady() {
        state.ready = true;
        applyAll();
        call('set_canvas_hud', 0);
        $('#loader').classList.add('done');
        $('#btn-play').disabled = false;
        $('#btn-timeattack').disabled = false;
        $('#btn-daily').disabled = false;
        if (document.activeElement === document.body) $('#btn-play').focus({ preventScroll: true });
        resizeCanvas();
    }

    function supportsWebGL2() {
        try { return !!document.createElement('canvas').getContext('webgl2'); }
        catch (e) { return false; }
    }

    function boot() {
        applyLanguage();
        renderBuildLabel();
        renderDailyButton();
        setInterval(function () { if (!state.inRun) renderDailyButton(); }, 30000);
        syncSettingsUi();
        initTouch();
        loadGlobalStats();
        requestAnimationFrame(pageLoop);

        if (!supportsWebGL2()) {
            showError('Browserul nu suportă WebGL 2',
                'Tornada 3D are nevoie de WebGL 2. Folosește o versiune recentă de Chrome, Edge, Firefox sau Safari și verifică dacă accelerarea hardware este activată.');
            return;
        }
        resizeCanvas();
        window.Module = {
            canvas: canvas,
            locateFile: function (path) {
                if (/\.wasm$/.test(path)) return build.wasm;
                if (/\.data$/.test(path)) return build.data;
                return path;
            },
            print: function (t) { console.log(t); },
            printErr: function (t) { console.warn(t); },
            setStatus: function (text) {
                // "Downloading data... (12345/67890)"
                var m = /\((\d+(?:\.\d+)?)\/(\d+)\)/.exec(text || '');
                if (m) setProgress(0.2 + 0.7 * (+m[1] / +m[2]), 'Se descarcă… {p}%', { p: Math.round(100 * +m[1] / +m[2]) });
            },
            monitorRunDependencies: function (left) {
                if (left === 0) setProgress(0.95, 'Pregătire…');
            },
            postRun: [onReady],   // runs after main(): the game is waiting in its menu
            onAbort: function () {
                showError('Jocul s-a oprit neașteptat', 'A apărut o eroare internă. Reîncarcă pagina pentru a încerca din nou.');
            }
        };
        setProgress(0.08, 'Se descarcă…');
        var s = document.createElement('script');
        s.src = build.js;
        s.async = true;
        s.onerror = function () {
            showError('Jocul nu a putut fi descărcat', 'Verifică conexiunea la internet și reîncarcă pagina.');
        };
        document.body.appendChild(s);
    }

    window.addEventListener('error', function (e) {
        if (!state.ready && e && e.filename && /tornado/.test(e.filename)) {
            showError('Jocul nu a putut porni', String(e.message || 'Eroare necunoscută'));
        }
    });

    // ── Offline play + install ───────────────────────────────────────
    // Only deployed builds register the worker: in dev it would serve stale
    // files after every rebuild, so any leftover registration is removed.
    if ('serviceWorker' in navigator) {
        if (build.build !== 'dev') {
            var hadController = !!navigator.serviceWorker.controller;
            window.addEventListener('load', function () {
                // updateViaCache 'none': update checks always reach the server, even
                // where a CDN rewrites sw.js's Cache-Control into a long max-age.
                navigator.serviceWorker.register('sw.js', { updateViaCache: 'none' })
                    .catch(function () { /* offline mode is optional */ });
            });
            navigator.serviceWorker.addEventListener('controllerchange', function () {
                // A new deploy took over. Never reload mid-run; just say so.
                if (hadController) toast(t('Versiune nouă disponibilă — reîncarcă pagina când termini runda.'));
                hadController = true;
            });
        } else {
            navigator.serviceWorker.getRegistrations().then(function (regs) {
                regs.forEach(function (r) { r.unregister(); });
            }).catch(function () {});
        }
    }

    var installPrompt = null;
    var btnInstall = $('#btn-install');
    window.addEventListener('beforeinstallprompt', function (e) {
        e.preventDefault();              // show our own button instead of the mini-infobar
        installPrompt = e;
        btnInstall.hidden = false;
    });
    btnInstall.addEventListener('click', function () {
        if (!installPrompt) return;
        installPrompt.prompt();
        installPrompt.userChoice.then(function () {
            installPrompt = null;
            btnInstall.hidden = true;
        });
    });
    window.addEventListener('appinstalled', function () {
        installPrompt = null;
        btnInstall.hidden = true;
        toast(t('Tornada 3D a fost instalată'));
    });

    window.addEventListener('pagehide', function () {
        if (state.ready) call('set_paused', 1);
    });

    boot();
})();

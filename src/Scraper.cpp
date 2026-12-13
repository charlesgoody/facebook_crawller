#include "Scraper.h"
#include "Utils.h"
#include "Sanitize.h"
#include <unordered_set>

// ── JS Extraction Script ──────────────────────────────────────────────────────
//
// Strategy:
//   1. Scan all visible <a href> elements.
//   2. Keep only links whose href looks like a Facebook personal profile.
//   3. Discard:
//        • Reels / Videos / Watch
//        • Posts, Stories, Photos
//        • Groups, Pages, Events, Marketplace
//        • Ads / Sponsored content (detected via ancestor attributes)
//        • Navigation / utility links
//   4. Normalize URLs (strip tracking params, keep only id= for profile.php).
//   5. Deduplicate and post back as "SCRAPED|url1|url2|..."
//
// When to click Scrape:
//   • After opening a post: catches all visible comment-author profile links.
//   • After opening the Reactions popup: catches all visible reactor profile links.
//   Run it multiple times as you scroll / switch reaction tabs to accumulate more.
//
// Update selectors here (kExtractionScript) when Facebook changes its DOM.
// ─────────────────────────────────────────────────────────────────────────────

// Scripts are stored as narrow UTF-8 strings to avoid MSVC's wchar_t literal
// size limit (C2026). Converted to std::wstring via Utils::Utf8ToWide at call time.
static const char kExtractionScript[] = R"SCRAPE(
(function () {
    'use strict';

    var FB_BASE    = 'https://www.facebook.com';
    var FB_MOBILE  = 'https://m.facebook.com';

    // ── URL patterns that are NEVER personal profiles ─────────────────────────
    var SKIP_PATH_CONTAINS = [
        '/reel/', '/reels/',
        '/watch', '/live/',
        '/videos/', '/video.php',
        '/photo/', '/photos/', '/photo.php',
        '/posts/', '/permalink/',
        '/stories/', '/story.php',
        '/events/', '/event.php',
        '/groups/',
        '/pages/', '/pg/',
        '/marketplace/',
        '/hashtag/',
        '/gaming/',
        '/news/',
        '/ads/',
        '/ad_campaign/',
        '/fundraisers/',
        '/memories/',
        '/saved/',
        '/bookmarks/',
        '/checkpoint/',
        '/login', '/logout',
        '/dialog/',
        '/sharer/',
        '/share/',
        '/search/',
        '/help',
        '/settings',
        '/notifications',
        '/messages/',
        '/flx/',
    ];

    // EXACT query param names that indicate non-profile content.
    // These are checked via URLSearchParams.has() — NOT substring search —
    // to avoid false positives (e.g. '?__av=x' used to match 'v=' as a substring).
    var SKIP_EXACT_PARAMS = [
        'story_fbid',  // story URLs
        'fbid',        // photo / post direct links
        // 'v' intentionally removed: ?v=timeline is a valid profile tab
        // 'action' intentionally removed: too broad, breaks many reaction links
    ];

    // Single-path-segment names that are NOT usernames
    var NOT_USERNAME = new Set([
        'reel','reels','watch','live','gaming','marketplace',
        'groups','pages','events','hashtag','photos','videos',
        'stories','story','login','logout','home','notifications',
        'messages','friends','search','settings','help','ads',
        'news','saved','bookmarks','memories','fundraisers',
        'weather','jobs','flx','share','sharer','plugins','dialog',
        'about','privacy','legal','terms','cookie',
    ]);

    // Localized "Sponsored" labels used by Facebook across languages.
    // Facebook renders these as aria-label on the ad wrapper element.
    var SPONSORED_LABELS = new Set([
        'sponsored',        // English
        'advertisement',    // English alt
        '贊助',             // Traditional Chinese
        '赞助',             // Simplified Chinese
        'publicité',        // French
        'gesponsert',       // German
        'patrocinado',      // Spanish / Portuguese
        'sponsorizzato',    // Italian
        'gesponsord',       // Dutch
        '광고',             // Korean
        '広告',             // Japanese
        'реклама',          // Russian
    ]);

    // ── Ad / sponsored detection ───────────────────────────────────────────────
    // Walk up the DOM from a link and check for Facebook ad markers.
    function isInsideAd(el) {
        var node = el;
        for (var depth = 0; depth < 20 && node; depth++) {
            if (node.getAttribute) {
                // Facebook Comet (React) ad attributes
                if (node.getAttribute('data-ad-comet-preview') !== null) return true;
                if (node.getAttribute('data-ad-preview')       !== null) return true;
                // NOTE: data-ad-rendering-role is intentionally NOT checked here —
                // it also appears on some non-ad feed containers in Comet and would
                // give false positives on reaction modal links.

                // Classic FB ad marker
                if (node.getAttribute('data-pagelet') === 'FeedSidebarAd') return true;
                // aria-label="Sponsored" (or localized equivalent)
                var al = (node.getAttribute('aria-label') || '').trim().toLowerCase();
                if (SPONSORED_LABELS.has(al)) return true;
            }
            // Sponsored text as a SPAN directly inside an <a href="#">
            if (node.tagName === 'SPAN') {
                var txt = (node.textContent || '').trim().toLowerCase();
                if (SPONSORED_LABELS.has(txt)) {
                    var parent = node.parentElement;
                    if (parent && parent.tagName === 'A') {
                        var ph = (parent.getAttribute('href') || '');
                        if (ph === '#' || ph === '' || ph.includes('/ads/')) return true;
                    }
                }
            }
            node = node.parentElement;
        }
        return false;
    }

    // ── URL validation & normalisation ────────────────────────────────────────
    function shouldSkip(href) {
        if (!href) return true;
        // Must be facebook.com (www, m, or mbasic)
        if (!href.includes('facebook.com')) return true;
        // Anchors-only or javascript: links
        if (/^(javascript:|#$)/.test(href)) return true;

        // Check path segments
        try {
            var u = new URL(href);
            var path = u.pathname;
            for (var i = 0; i < SKIP_PATH_CONTAINS.length; i++) {
                if (path.includes(SKIP_PATH_CONTAINS[i])) return true;
            }
            // Use URLSearchParams.has() for exact param name matching.
            // Previously used search.includes('v=') which incorrectly matched
            // tracking params like ?__av=... or ?sv=... and dropped valid profile links.
            var params = u.searchParams;
            for (var j = 0; j < SKIP_EXACT_PARAMS.length; j++) {
                if (params.has(SKIP_EXACT_PARAMS[j])) return true;
            }
        } catch(e) { return true; }

        return false;
    }

    function normalizeProfile(href) {
        try {
            var u = new URL(href);
            var path = u.pathname.replace(/\/+$/, '');  // strip trailing slashes

            // Case 1: profile.php?id=NUMERIC_ID
            if (path === '/profile.php') {
                var id = u.searchParams.get('id');
                if (id && /^\d{5,}$/.test(id))
                    return FB_BASE + '/profile.php?id=' + id;
                return null;
            }

            // Case 2: /people/<display-name>/<numeric-id>
            if (path.startsWith('/people/')) {
                var parts = path.split('/').filter(Boolean);
                // Need at least /people/Name
                if (parts.length >= 2)
                    return FB_BASE + '/' + parts.join('/');
                return null;
            }

            // Case 3: /<username>  — exactly one non-numeric, non-reserved segment
            var segs = path.split('/').filter(Boolean);
            if (segs.length === 1) {
                var s = segs[0];
                if (!NOT_USERNAME.has(s.toLowerCase())
                    && !/^\d+$/.test(s)
                    && s.length >= 2
                    && /^[\w.]+$/.test(s))          // only valid username chars
                {
                    return FB_BASE + '/' + s;
                }
            }
        } catch(e) {}
        return null;
    }

    // ── Detect current user's own profile (to exclude it) ────────────────────
    var selfUrl = null;
    (function detectSelf() {
        // Comet puts the logged-in user's name/avatar in the left-side nav or
        // top-right corner; look for common selector patterns.
        var candidates = document.querySelectorAll(
            'a[href][aria-label="Your profile"], ' +
            '[data-testid="blue_bar_profile_link"] a[href], ' +
            'a[href][data-navitem="profile"]'
        );
        for (var i = 0; i < candidates.length; i++) {
            var n = normalizeProfile(candidates[i].href);
            if (n) { selfUrl = n; return; }
        }
        // Fallback: first valid profile link inside the primary nav region
        var nav = document.querySelector('[role="navigation"], [data-testid="left_nav_bar"]');
        if (nav) {
            var navLinks = nav.querySelectorAll('a[href]');
            for (var i = 0; i < navLinks.length; i++) {
                var n = normalizeProfile(navLinks[i].href);
                if (n) { selfUrl = n; return; }
            }
        }
    })();

    // ── Page-account detection ────────────────────────────────────────────────
    // Returns true if the <a> element appears to link to a Facebook Page
    // (not a personal profile).  We look for a "Like Page" CTA button that
    // Facebook renders next to page entries in reactions lists / comment threads.
    function isPageLink(aEl) {
        var container = aEl.parentElement;
        for (var d = 0; d < 6 && container; d++) {
            var btns = container.querySelectorAll('[role="button"], button');
            for (var bi = 0; bi < btns.length; bi++) {
                var lbl = (btns[bi].getAttribute('aria-label') || '').toLowerCase().trim();
                var txt = (btns[bi].textContent   || '').toLowerCase().trim();
                // "Like Page" / "對粉絲專頁說讚" only appears next to Page accounts
                if (lbl === 'like page' || lbl === '對粉絲專頁說讚' ||
                    txt === 'like page' || txt === '對粉絲專頁說讚') return true;
            }
            container = container.parentElement;
        }
        return false;
    }

    // ── Main scan ─────────────────────────────────────────────────────────────
    var seen  = new Set();
    var found = [];

    // Pass 1: standard <a href> links in the main document
    document.querySelectorAll('a[href]').forEach(function (a) {
        var href = a.href;
        if (shouldSkip(href))    return;
        if (isInsideAd(a))       return;
        if (isPageLink(a))       return;

        var norm = normalizeProfile(href);
        if (!norm)               return;
        if (norm === selfUrl)    return;  // skip own profile
        if (seen.has(norm))      return;
        seen.add(norm);
        found.push(norm);
    });

    // Pass 2: data-profileid attributes — used by Facebook Comet's reactions
    // popup. The popup renders list items with this attribute even when the
    // <a> href is a hash or missing.
    document.querySelectorAll('[data-profileid]').forEach(function (el) {
        var pid = el.getAttribute('data-profileid');
        if (!pid || !/^\d{5,}$/.test(pid)) return;
        var norm = FB_BASE + '/profile.php?id=' + pid;
        if (norm === selfUrl)    return;
        if (seen.has(norm))      return;
        seen.add(norm);
        found.push(norm);
    });

    // Pass 3: data-hovercard attributes — classic Facebook and some Comet
    // elements embed the user ID in the hovercard URL.
    document.querySelectorAll('[data-hovercard]').forEach(function (el) {
        var hc = el.getAttribute('data-hovercard') || '';
        var m  = hc.match(/[?&]id=(\d{5,})/);
        if (!m) return;
        var norm = FB_BASE + '/profile.php?id=' + m[1];
        if (norm === selfUrl)    return;
        if (seen.has(norm))      return;
        seen.add(norm);
        found.push(norm);
    });

    // Pass 4: same-origin iframes (some FB dialogs render inside iframes)
    try {
        document.querySelectorAll('iframe').forEach(function (iframe) {
            try {
                var iDoc = iframe.contentDocument || (iframe.contentWindow && iframe.contentWindow.document);
                if (!iDoc) return;
                iDoc.querySelectorAll('a[href]').forEach(function (a) {
                    var href = a.href;
                    if (shouldSkip(href)) return;
                    if (isInsideAd(a))    return;
                    var norm = normalizeProfile(href);
                    if (!norm || norm === selfUrl || seen.has(norm)) return;
                    seen.add(norm);
                    found.push(norm);
                });
            } catch(e) {}  // cross-origin iframe: SecurityError, ignore
        });
    } catch(e) {}

    var payload = 'SCRAPED|' + found.join('|');
    window.chrome.webview.postMessage(payload);
    return found.length;
})();
)SCRAPE";

// ── Auto-scroll script ────────────────────────────────────────────────────────
//
// Clicks "View more comments / replies" buttons and scrolls the page over
// multiple rounds, extracting profiles after each round.
// Posts SCRAPED|... messages incrementally (handled by existing receiver).
// Posts AUTO_SCROLL_DONE|<total> when finished.
//
static const char kAutoScrollScript[] = R"AUTOSCROLL(
(function () {
    'use strict';

    var FB_BASE = 'https://www.facebook.com';
    var MAX_ROUNDS   = 25;   // max click+scroll iterations
    var ROUND_MS     = 1400; // ms to wait after each click/scroll
    var SCROLL_STEP  = 700;  // px per scroll step

    // ── Shared "more comments" button labels ──────────────────────────────────
    var MORE_LABELS = [
        'view more comments', 'view more replies', 'see more comments',
        'load more comments', 'load more', 'more comments',
        '查看更多留言', '查看更多回覆', '顯示更多', '載入更多留言',
        '更多留言', '更多回覆',
    ];

    // ── Profile extraction helpers (duplicated from extraction script) ─────────
    var SKIP_PATH_CONTAINS = [
        '/reel/','/reels/','/watch','/live/','/videos/','/video.php',
        '/photo/','/photos/','/photo.php','/posts/','/permalink/',
        '/stories/','/story.php','/events/','/event.php','/groups/',
        '/pages/','/pg/','/marketplace/','/hashtag/','/gaming/','/news/',
        '/ads/','/ad_campaign/','/fundraisers/','/memories/','/saved/',
        '/bookmarks/','/checkpoint/','/login','/logout','/dialog/',
        '/sharer/','/share/','/search/','/help','/settings','/notifications',
        '/messages/','/flx/',
    ];
    var SKIP_EXACT_PARAMS = ['story_fbid', 'fbid'];
    var NOT_USERNAME = new Set([
        'reel','reels','watch','live','gaming','marketplace','groups','pages',
        'events','hashtag','photos','videos','stories','story','login','logout',
        'home','notifications','messages','friends','search','settings','help',
        'ads','news','saved','bookmarks','memories','fundraisers','weather',
        'jobs','flx','share','sharer','plugins','dialog','about','privacy',
        'legal','terms','cookie',
    ]);
    var SPONSORED_LABELS = new Set([
        'sponsored','advertisement','贊助','赞助','publicité','gesponsert',
        'patrocinado','sponsorizzato','gesponsord','광고','広告','реклама',
    ]);

    function shouldSkip(href) {
        if (!href || !href.includes('facebook.com')) return true;
        if (/^(javascript:|#$)/.test(href)) return true;
        try {
            var u = new URL(href);
            var path = u.pathname;
            for (var i = 0; i < SKIP_PATH_CONTAINS.length; i++)
                if (path.includes(SKIP_PATH_CONTAINS[i])) return true;
            var p = u.searchParams;
            for (var j = 0; j < SKIP_EXACT_PARAMS.length; j++)
                if (p.has(SKIP_EXACT_PARAMS[j])) return true;
        } catch(e) { return true; }
        return false;
    }

    function isInsideAd(el) {
        var node = el;
        for (var d = 0; d < 20 && node; d++) {
            if (node.getAttribute) {
                if (node.getAttribute('data-ad-comet-preview') !== null) return true;
                if (node.getAttribute('data-ad-preview')       !== null) return true;
                if (node.getAttribute('data-pagelet') === 'FeedSidebarAd') return true;
                var al = (node.getAttribute('aria-label') || '').trim().toLowerCase();
                if (SPONSORED_LABELS.has(al)) return true;
            }
            if (node.tagName === 'SPAN') {
                var t = (node.textContent || '').trim().toLowerCase();
                if (SPONSORED_LABELS.has(t)) {
                    var par = node.parentElement;
                    if (par && par.tagName === 'A') {
                        var ph = (par.getAttribute('href') || '');
                        if (ph === '#' || ph === '' || ph.includes('/ads/')) return true;
                    }
                }
            }
            node = node.parentElement;
        }
        return false;
    }

    function normalizeProfile(href) {
        try {
            var u = new URL(href);
            var path = u.pathname.replace(/\/+$/, '');
            if (path === '/profile.php') {
                var id = u.searchParams.get('id');
                if (id && /^\d{5,}$/.test(id))
                    return FB_BASE + '/profile.php?id=' + id;
                return null;
            }
            if (path.startsWith('/people/')) {
                var parts = path.split('/').filter(Boolean);
                if (parts.length >= 2) return FB_BASE + '/' + parts.join('/');
                return null;
            }
            var segs = path.split('/').filter(Boolean);
            if (segs.length === 1) {
                var s = segs[0];
                if (!NOT_USERNAME.has(s.toLowerCase()) && !/^\d+$/.test(s)
                    && s.length >= 2 && /^[\w.]+$/.test(s))
                    return FB_BASE + '/' + s;
            }
        } catch(e) {}
        return null;
    }

    // ── State shared across rounds ────────────────────────────────────────────
    window.__fbAutoScrollStop = false;
    var seen  = new Set();
    var total = 0;
    var round = 0;

    function collectProfiles() {
        var batch = [];
        document.querySelectorAll('a[href]').forEach(function(a) {
            var href = a.href;
            if (shouldSkip(href) || isInsideAd(a)) return;
            var norm = normalizeProfile(href);
            if (!norm || seen.has(norm)) return;
            seen.add(norm); batch.push(norm);
        });
        document.querySelectorAll('[data-profileid]').forEach(function(el) {
            var pid = el.getAttribute('data-profileid');
            if (!pid || !/^\d{5,}$/.test(pid)) return;
            var norm = FB_BASE + '/profile.php?id=' + pid;
            if (seen.has(norm)) return;
            seen.add(norm); batch.push(norm);
        });
        document.querySelectorAll('[data-hovercard]').forEach(function(el) {
            var hc = el.getAttribute('data-hovercard') || '';
            var m  = hc.match(/[?&]id=(\d{5,})/);
            if (!m) return;
            var norm = FB_BASE + '/profile.php?id=' + m[1];
            if (seen.has(norm)) return;
            seen.add(norm); batch.push(norm);
        });
        if (batch.length > 0) {
            total += batch.length;
            window.chrome.webview.postMessage('SCRAPED|' + batch.join('|'));
        }
    }

    function clickMoreButtons() {
        var clicked = 0;
        var els = document.querySelectorAll('[role="button"], button, a');
        els.forEach(function(el) {
            if (!el.offsetParent) return;  // skip hidden
            var txt = (el.textContent || '').trim().toLowerCase();
            for (var i = 0; i < MORE_LABELS.length; i++) {
                if (txt.includes(MORE_LABELS[i])) {
                    try { el.click(); clicked++; } catch(e) {}
                    return;
                }
            }
        });
        return clicked;
    }

    // ── Smart scroll: prefer dialog/popup over background page ───────────────
    // Picks the tallest scrollable child of any open [role="dialog"] so that
    // the reactions-list or comments panel scrolls, not the background page.
    function smartScroll() {
        var dialogs = document.querySelectorAll('[role="dialog"], [aria-modal="true"]');
        for (var di = dialogs.length - 1; di >= 0; di--) {
            var dlg = dialogs[di];
            var best = null, bestH = 0;
            var children = dlg.querySelectorAll('*');
            for (var ai = 0; ai < children.length; ai++) {
                var el = children[ai];
                if (el.clientHeight < 100) continue;
                if (el.scrollHeight <= el.clientHeight + 10) continue;
                var ov = window.getComputedStyle(el).overflowY;
                if (ov !== 'auto' && ov !== 'scroll') continue;
                if (el.clientHeight > bestH) { best = el; bestH = el.clientHeight; }
            }
            if (best) {
                best.scrollTop += SCROLL_STEP;
                best.dispatchEvent(new Event('scroll', { bubbles: true }));
                return true;
            }
            if (dlg.scrollHeight > dlg.clientHeight + 10) {
                dlg.scrollTop += SCROLL_STEP;
                dlg.dispatchEvent(new Event('scroll', { bubbles: true }));
                return true;
            }
        }
        window.scrollBy(0, SCROLL_STEP);
        return false;
    }

    // ── Round loop ────────────────────────────────────────────────────────────
    // collect() at the START of each tick picks up DOM nodes React rendered
    // during the previous ROUND_MS wait (async re-render after scroll).
    function tick() {
        collectProfiles();
        if (window.__fbAutoScrollStop || round >= MAX_ROUNDS) {
            window.chrome.webview.postMessage('AUTO_SCROLL_DONE|' + total);
            return;
        }
        clickMoreButtons();
        smartScroll();
        round++;
        setTimeout(tick, ROUND_MS);
    }

    // Kick off: first scroll immediately, then ticks collect results each round.
    smartScroll();
    setTimeout(tick, ROUND_MS);
})();
)AUTOSCROLL";

// ── Diagnostic script ─────────────────────────────────────────────────────────
//
// Reports DOM stats to help debug extraction issues.
// Posts: DIAG|totalAnchors|fbAnchors|skippedByPath|skippedByParam|
//             skippedByNormalize|adFiltered|pageFiltered|passed
//        followed by up to 10 sample found URLs
//
static const char kDiagnosticScript[] = R"DIAG(
(function () {
    'use strict';
    var FB_BASE = 'https://www.facebook.com';
    var SKIP_PATH = ['/reel/','/reels/','/watch','/live/','/videos/','/video.php',
        '/photo/','/photos/','/photo.php','/posts/','/permalink/',
        '/stories/','/story.php','/events/','/event.php','/groups/',
        '/pages/','/pg/','/marketplace/','/hashtag/','/gaming/','/news/',
        '/ads/','/ad_campaign/','/fundraisers/','/memories/','/saved/',
        '/bookmarks/','/checkpoint/','/login','/logout','/dialog/',
        '/sharer/','/share/','/search/','/help','/settings','/notifications',
        '/messages/','/flx/'];
    var SKIP_P = ['story_fbid','fbid'];
    var NOT_UN = new Set(['reel','reels','watch','live','gaming','marketplace',
        'groups','pages','events','hashtag','photos','videos','stories','story',
        'login','logout','home','notifications','messages','friends','search',
        'settings','help','ads','news','saved','bookmarks','memories',
        'fundraisers','weather','jobs','flx','share','sharer','plugins',
        'dialog','about','privacy','legal','terms','cookie']);
    var SPONSORED = new Set(['sponsored','advertisement','贊助','赞助']);

    function chkSkip(href) {
        if (!href || !href.includes('facebook.com')) return 'not-fb';
        if (/^(javascript:|#$)/.test(href)) return 'js-or-hash';
        try {
            var u = new URL(href);
            for (var i = 0; i < SKIP_PATH.length; i++)
                if (u.pathname.includes(SKIP_PATH[i])) return 'path:'+SKIP_PATH[i];
            for (var j = 0; j < SKIP_P.length; j++)
                if (u.searchParams.has(SKIP_P[j])) return 'param:'+SKIP_P[j];
        } catch(e) { return 'bad-url'; }
        return null;
    }

    function chkNorm(href) {
        try {
            var u = new URL(href), path = u.pathname.replace(/\/+$/,'');
            if (path === '/profile.php') {
                var id = u.searchParams.get('id');
                return (id && /^\d{5,}$/.test(id)) ? 'ok' : 'profile.php-no-id';
            }
            if (path.startsWith('/people/'))
                return path.split('/').filter(Boolean).length >= 2 ? 'ok' : 'people-short';
            var segs = path.split('/').filter(Boolean);
            if (segs.length !== 1) return 'multi-seg('+segs.length+'):'+path;
            var s = segs[0];
            if (NOT_UN.has(s.toLowerCase())) return 'reserved:'+s;
            if (/^\d+$/.test(s)) return 'numeric-slug';
            if (s.length < 2) return 'slug-too-short';
            if (!/^[\w.]+$/.test(s)) return 'bad-chars:'+s;
            return 'ok';
        } catch(e) { return 'exception'; }
    }

    function isAd(el) {
        var node = el;
        for (var d = 0; d < 15 && node; d++) {
            if (node.getAttribute) {
                if (node.getAttribute('data-ad-comet-preview') !== null) return true;
                if (node.getAttribute('data-ad-preview')       !== null) return true;
                var al = (node.getAttribute('aria-label') || '').toLowerCase().trim();
                if (SPONSORED.has(al)) return true;
            }
            node = node.parentElement;
        }
        return false;
    }

    var stats = { total:0, notFb:0, jsHash:0, path:0, param:0, norm:0, ad:0, passed:0 };
    var samples = [];
    var normFail = {};

    document.querySelectorAll('a[href]').forEach(function(a) {
        stats.total++;
        var href = a.href;
        var skip = chkSkip(href);
        if (skip) {
            if (skip === 'not-fb' || skip === 'js-or-hash' || skip === 'bad-url') stats.notFb++;
            else if (skip.startsWith('path:')) stats.path++;
            else stats.param++;
            return;
        }
        if (isAd(a)) { stats.ad++; return; }
        var nr = chkNorm(href);
        if (nr !== 'ok') {
            stats.norm++;
            normFail[nr] = (normFail[nr] || 0) + 1;
            return;
        }
        stats.passed++;
        if (samples.length < 10) samples.push(href);
    });

    // Also count data-profileid
    var pids = document.querySelectorAll('[data-profileid]');
    var hcs  = document.querySelectorAll('[data-hovercard]');

    var normFailStr = Object.keys(normFail).map(function(k){ return k+'×'+normFail[k]; }).join(',');
    var msg = 'DIAG'
        + '|anchors='    + stats.total
        + '|not-fb='     + stats.notFb
        + '|path='       + stats.path
        + '|param='      + stats.param
        + '|norm='       + stats.norm
        + '|ad='         + stats.ad
        + '|passed='     + stats.passed
        + '|profileid='  + pids.length
        + '|hovercard='  + hcs.length
        + '|normFail=['  + normFailStr + ']'
        + (samples.length ? '|samples=' + samples.join(',') : '');
    window.chrome.webview.postMessage(msg);
    return stats;
})();
)DIAG";

// ─────────────────────────────────────────────────────────────────────────────

std::wstring Scraper::GetExtractionScript() {
    return Utils::Utf8ToWide(kExtractionScript);
}

std::wstring Scraper::GetAutoScrollScript() {
    return Utils::Utf8ToWide(kAutoScrollScript);
}

std::wstring Scraper::GetAutoScrollStopScript() {
    return L"window.__fbAutoScrollStop = true;";
}

std::wstring Scraper::GetDiagnosticScript() {
    return Utils::Utf8ToWide(kDiagnosticScript);
}

bool Scraper::IsScrapePayload(const std::wstring& payload) {
    return payload.rfind(L"SCRAPED|", 0) == 0;
}

bool Scraper::IsAutoScrollDone(const std::wstring& payload) {
    return payload.rfind(L"AUTO_SCROLL_DONE|", 0) == 0;
}

bool Scraper::IsDiagPayload(const std::wstring& payload) {
    return payload.rfind(L"DIAG|", 0) == 0;
}

std::vector<ResultRow> Scraper::ParsePayload(const std::wstring& payload) {
    std::vector<ResultRow> rows;
    if (!IsScrapePayload(payload)) return rows;

    // Skip the 8-char "SCRAPED|" prefix
    auto parts = Utils::Split(payload.substr(8), L'|');
    for (auto& p : parts) {
        auto trimmed = Utils::Trim(p);
        // Only keep real Facebook URLs; the payload comes from page script and
        // must not be able to smuggle local paths or other schemes in.
        if (!trimmed.empty() && Sanitize::IsFacebookUrl(trimmed)) {
            ResultRow r;
            r.profileUrl = trimmed;
            rows.push_back(std::move(r));
        }
    }
    return rows;
}

std::vector<ResultRow> Scraper::Deduplicate(std::vector<ResultRow> rows) {
    std::unordered_set<std::wstring> seen;
    std::vector<ResultRow> out;
    for (auto& r : rows) {
        if (seen.insert(r.profileUrl).second)
            out.push_back(std::move(r));
    }
    return out;
}

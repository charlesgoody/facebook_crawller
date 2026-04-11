#include "Scraper.h"
#include "Utils.h"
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

static const wchar_t* kExtractionScript = LR"JS(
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

    var SKIP_QUERY_PARAMS = [
        'story_fbid=',
        'fbid=',
        'v=',              // video param
        'action=',
        'ref=embed',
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

    // ── Ad / sponsored detection ───────────────────────────────────────────────
    // Walk up the DOM from a link and check for Facebook ad markers.
    function isInsideAd(el) {
        var node = el;
        for (var depth = 0; depth < 20 && node; depth++) {
            if (node.getAttribute) {
                // Facebook Comet (React) ad attributes
                if (node.getAttribute('data-ad-comet-preview') !== null) return true;
                if (node.getAttribute('data-ad-preview')       !== null) return true;
                if (node.getAttribute('data-ad-rendering-role') !== null) return true;
                // Classic FB ad marker
                if (node.getAttribute('data-pagelet') === 'FeedSidebarAd') return true;
                // aria-label="Sponsored" on the wrapper element
                var al = (node.getAttribute('aria-label') || '').trim().toLowerCase();
                if (al === 'sponsored' || al === 'advertisement') return true;
            }
            // Also check for a "Sponsored" text label rendered as a link with href="#"
            // which Facebook injects next to sponsored posts
            if (node.tagName === 'SPAN') {
                var txt = (node.textContent || '').trim();
                if (txt === 'Sponsored') {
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
            var search = u.search;
            for (var j = 0; j < SKIP_QUERY_PARAMS.length; j++) {
                if (search.includes(SKIP_QUERY_PARAMS[j])) return true;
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

    // ── Main scan ─────────────────────────────────────────────────────────────
    var seen  = new Set();
    var found = [];

    document.querySelectorAll('a[href]').forEach(function (a) {
        var href = a.href;
        if (shouldSkip(href))    return;
        if (isInsideAd(a))       return;

        var norm = normalizeProfile(href);
        if (!norm)               return;
        if (seen.has(norm))      return;
        seen.add(norm);
        found.push(norm);
    });

    var payload = 'SCRAPED|' + found.join('|');
    window.chrome.webview.postMessage(payload);
    return found.length;
})();
)JS";

// ─────────────────────────────────────────────────────────────────────────────

std::wstring Scraper::GetExtractionScript() {
    return kExtractionScript;
}

bool Scraper::IsScrapePayload(const std::wstring& payload) {
    return payload.rfind(L"SCRAPED|", 0) == 0;
}

std::vector<ResultRow> Scraper::ParsePayload(const std::wstring& payload) {
    std::vector<ResultRow> rows;
    if (!IsScrapePayload(payload)) return rows;

    // Skip the 8-char "SCRAPED|" prefix
    auto parts = Utils::Split(payload.substr(8), L'|');
    for (auto& p : parts) {
        auto trimmed = Utils::Trim(p);
        if (!trimmed.empty()) {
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

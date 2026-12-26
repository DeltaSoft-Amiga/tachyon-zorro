// The light YouTube page (lib/ligero.dash): from the data inside YouTube's own HTML (ytInitialData) to a plain page:
// the video, its title, channel and description, and the lists of videos (related, results, a channel, a playlist).
// (d: the data; url: the page's address; t: the texts of the interface) -> HTML in ASCII, "" if there is nothing to show.
(function (d, url, t) {
'use strict';
function esc(s) {
    return String(s).replace(/[&<>"]|[^\x00-\x7e]/gu, function (c) { return '&#' + c.codePointAt(0) + ';'; });
}
function txt(o) {
    if (!o) return '';
    if (typeof o === 'string') return o;
    if (o.simpleText) return o.simpleText;
    if (o.content) return o.content;
    if (o.runs) return o.runs.map(function (r) { return r.text || ''; }).join('');
    return '';
}
// every value under the name k, in order, without looking inside the ones found
function all(o, k, r) {
    r = r || [];
    if (o && typeof o === 'object') {
        if (Array.isArray(o)) for (var i = 0; i < o.length; i++) all(o[i], k, r);
        else for (var p in o) if (p === k) r.push(o[p]); else all(o[p], k, r);
    }
    return r;
}
function one(o, k) { return all(o, k)[0]; }
function page(o) {
    var e = one(o, 'webCommandMetadata');
    return e && /^\/[@cu]/.test(e.url || '') ? 'https://www.youtube.com' + e.url : '';
}
function link(u, s) { return u ? '<a href="' + esc(u) + '">' + s + '</a>' : s; }

var seen = {}, count = 0, shorts = '';
function item(id, title, info, time, list) {
    if (!title || seen[id] || !/^[\w-]+$/.test(id)) return '';
    seen[id] = 1;
    count++;
    var u = list ? 'https://www.youtube.com/playlist?list=' + id : 'https://www.youtube.com/watch?v=' + id;
    var img = list ? list : 'https://i.ytimg.com/vi/' + id + '/mqdefault.jpg';
    return '<a class=v href="' + u + '"><img width=168 height=94 src="' + esc(img) + '" alt=""><span class=i><b>' + esc(title) +
        '</b><span class=g>' + esc(info.concat(time).filter(Boolean).join(' - ')) + '</span></span></a>';
}
var KINDS = {
    lockupViewModel: function (v) {
        var m = v.metadata && v.metadata.lockupMetadataViewModel, type = v.contentType || '', info = [], th;
        if (!m || !v.contentId) return '';
        all(m, 'metadataParts').forEach(function (l) { l.forEach(function (p) { info.push(txt(p.text)); }); });
        var badge = all(v.contentImage, 'thumbnailBadgeViewModel').map(function (b) { return b.text; }).filter(Boolean)[0];
        if (/VIDEO|SHORT/.test(type) || (!type && v.contentId.length === 11)) return item(v.contentId, txt(m.title), info, badge);
        if (/PLAYLIST|PODCAST|ALBUM/.test(type)) {
            th = one(v.contentImage, 'sources');
            return th && th[0] ? item(v.contentId, txt(m.title), info, badge, th[0].url) : '';
        }
        return '';
    },
    shortsLockupViewModel: function (v) {
        var r = one(v, 'reelWatchEndpoint'), o = v.overlayMetadata || {};
        // (after the videos: a search brings up to 30 of them before the first results)
        if (r) shorts += item(r.videoId, txt(o.primaryText), [txt(o.secondaryText)], 'Short');
        return '';
    },
    channelRenderer: function (v) {
        var u = page(v.navigationEndpoint), n = txt(v.title);
        return u && n ? '<p class=c>' + link(u, '<b>' + esc(n) + '</b>') + ' <span class=g>' + esc([txt(v.videoCountText), txt(v.subscriberCountText)].filter(Boolean).join(' - ')) + '</span></p>' : '';
    }
};
KINDS.videoRenderer = KINDS.gridVideoRenderer = KINDS.compactVideoRenderer = KINDS.playlistVideoRenderer = function (v) {
    return item(v.videoId, txt(v.title), [txt(v.ownerText || v.shortBylineText), txt(v.shortViewCountText || v.viewCountText), txt(v.publishedTimeText)], txt(v.lengthText));
};
function list(o) {
    var r = '';
    if (!o || typeof o !== 'object') return r;
    if (Array.isArray(o)) { for (var i = 0; i < o.length; i++) r += list(o[i]); return r; }
    for (var p in o) r += KINDS[p] ? KINDS[p](o[p]) : list(o[p]);
    return r;
}

var m = /[?&]v=([\w-]{11})/.exec(url), q = /[?&]search_query=([^&#]*)/.exec(url), body, title, words = '';
try { words = q ? decodeURIComponent(q[1].replace(/\+/g, ' ')) : ''; } catch (e) {}
if (m && /\/watch\?/.test(url)) {
    var first = one(d, 'videoPrimaryInfoRenderer'), second = one(d, 'videoSecondaryInfoRenderer');
    if (!first || !second) return '';
    title = txt(first.title);
    var owner = one(second, 'videoOwnerRenderer') || {}, count1 = one(first, 'videoViewCountRenderer') || {};
    var about = txt(second.attributedDescription || second.description);
    seen[m[1]] = 1;
    body = '<div class=p><div class=m><iframe width=640 height=360 src="https://www.youtube.com/embed/' + m[1] + '"></iframe><h1>' + esc(title) + '</h1><p>' +
        link(page(owner.navigationEndpoint), '<b>' + esc(txt(owner.title)) + '</b>') + ' <span class=g>' + esc([txt(owner.subscriberCountText), txt(count1.viewCount), txt(first.dateText)].filter(Boolean).join(' - ')) +
        '</span></p><p class=d>' + esc(about).replace(/https?:\/\/[^\s<]+/g, function (u) { return '<a class=u href="' + u + '">' + u + '</a>'; }).replace(/\n/g, '<br>') + '</p></div><div class=l>' + list(one(d, 'secondaryResults')) + '</div></div>';
} else {
    var meta = one(d, 'channelMetadataRenderer') || one(d, 'playlistMetadataRenderer');
    title = words || (meta && meta.title) || '';
    body = (words || !title ? '' : '<h1>' + esc(title) + '</h1>');
    if (meta && meta.vanityChannelUrl) {
        var base = meta.vanityChannelUrl.replace(/^http:/, 'https:');
        body += '<p>' + link(base + '/videos', esc(t.videos)) + ' &#183; ' + link(base + '/playlists', esc(t.playlists)) + '</p>';
    }
    body += list(d.contents);
    if (shorts) body += '<h1>Shorts</h1>' + shorts;
    // the front page without an account has no videos: the search box is what it is for
    if (!count && !/^https?:\/\/(www\.|m\.)?youtube\.com\/?([?#].*)?$/.test(url)) return '';
}
return '<!DOCTYPE html><html><head><meta charset=utf-8><title>' + (title ? esc(title) + ' - ' : '') + 'YouTube</title><style>' +
    'body{font:14px Arial,sans-serif;margin:8px 12px;color:#0f0f0f;background:#fff}h1{font-size:20px;margin:10px 0}a{color:inherit;text-decoration:none}a:hover b{text-decoration:underline}' +
    '.b{display:flex;align-items:center;margin-bottom:10px;border-bottom:1px solid #ddd;padding-bottom:8px}.b form{margin:0 16px;flex:none;width:440px;white-space:nowrap}.b .r{font-size:18px;color:#c00}' +
    '.v{display:flex;margin:0 0 8px}.v img{margin-right:8px;background:#eee;flex:none}.i b{display:block}.g{color:#606060;font-size:12px}' +
    '.p{display:flex}.m{width:640px;margin-right:20px;flex:none}.l{flex:1}.u,.f{color:#065fd4}</style></head><body><div class=b><a class=r href="https://www.youtube.com/"><b>YouTube</b></a>' +
    '<form action="https://www.youtube.com/results"><input name=search_query size=36 value="' + esc(words) + '"> <input type=submit value="' + esc(t.search) + '"></form>' +
    '<a class=f href="' + esc(url.replace(/#.*$/, '')) + '#tachyon-full">' + esc(t.full) + '</a></div>' + body + '</body></html>';
})

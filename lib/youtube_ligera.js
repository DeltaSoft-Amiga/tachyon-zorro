// La página ligera de YouTube (lib/youtube_ligera.dash): de los datos que YouTube trae en su propio HTML (ytInitialData), una
// página corriente, sin JavaScript: el vídeo (o el corto) con su título, su canal y su descripción, y las listas de vídeos (los de al
// lado, los resultados de una búsqueda, los de un canal o de una lista).
// La receta es de DeltaSoft-Amiga (lib/ligero_youtube.js de su rama tachyon-zorro, MIT), con algún cambio.
// (d: los datos; url: la dirección de la página; t: los textos de la interfaz) -> HTML en ASCII; "" si no hay nada que enseñar
(function (d, url, t) {
'use strict';
var YT = 'https://www.youtube.com';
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
// lo que hay con el nombre k, en su orden, sin mirar dentro de lo encontrado
function all(o, k, r) {
    r = r || [];
    if (o && typeof o === 'object') {
        if (Array.isArray(o)) for (var i = 0; i < o.length; i++) all(o[i], k, r);
        else for (var p in o) if (p === k) r.push(o[p]); else all(o[p], k, r);
    }
    return r;
}
function one(o, k) {
    if (!o || typeof o !== 'object') return undefined;
    if (!Array.isArray(o) && o[k] !== undefined) return o[k];
    for (var p in o) { var r = one(o[p], k); if (r !== undefined) return r; }
    return undefined;
}
// la página de un canal
function channel(o) {
    var r = '';
    all(o, 'webCommandMetadata').some(function (e) { if (/^\/(@|c\/|channel\/|user\/)/.test(e.url || '')) r = YT + e.url; return r; });
    return r;
}
function link(u, s) { return u ? '<a href="' + esc(u) + '">' + s + '</a>' : s; }
// una descripción, con sus enlaces y sus líneas
function about(o) {
    return esc(txt(o)).replace(/https?:\/\/[^\s<]+/g, function (u) { return '<a class=f href="' + u + '">' + u + '</a>'; }).replace(/\n/g, '<br>');
}
function info(l) { return l.filter(Boolean).join(' - '); }

var seen = {}, count = 0, shorts = '';
// un vídeo (o, con img, una lista de vídeos): quien lo subió va aparte, con el enlace a su canal
function item(id, title, who, whose, more, img) {
    if (!title || seen[id] || !/^[\w-]+$/.test(id)) return '';
    seen[id] = 1;
    count++;
    var u = YT + (img ? '/playlist?list=' : '/watch?v=') + id;
    return '<div class=v><a href="' + u + '"><img width=168 height=94 alt="" src="' + esc(img || 'https://i.ytimg.com/vi/' + id + '/mqdefault.jpg') +
        '"></a><div class=i>' + link(u, '<b>' + esc(title) + '</b>') + '<div class=g>' + (who ? link(whose, esc(who)) + '<br>' : '') + esc(info(more)) + '</div></div></div>';
}
var KINDS = {
    lockupViewModel: function (v) {
        var m = v.metadata && v.metadata.lockupMetadataViewModel, type = v.contentType || '', parts = [], th;
        if (!m || !v.contentId) return '';
        all(m, 'metadataParts').forEach(function (l) { l.forEach(function (p) { parts.push(txt(p.text)); }); });
        var whose = channel(m), who = whose ? parts.shift() : '';
        parts.push(all(v.contentImage, 'thumbnailBadgeViewModel').map(function (b) { return b.text; }).filter(Boolean)[0]);
        if (/VIDEO|SHORT/.test(type) || (!type && v.contentId.length === 11)) return item(v.contentId, txt(m.title), who, whose, parts);
        if (/PLAYLIST|PODCAST|ALBUM/.test(type)) {
            th = one(v.contentImage, 'sources');
            return th && th[0] ? item(v.contentId, txt(m.title), who, whose, parts, th[0].url) : '';
        }
        return '';
    },
    shortsLockupViewModel: function (v) {
        var r = one(v, 'reelWatchEndpoint'), o = v.overlayMetadata || {};
        // (detrás de los vídeos: una búsqueda trae hasta 30 antes de sus primeros resultados)
        if (r) shorts += item(r.videoId, txt(o.primaryText), '', '', [txt(o.secondaryText)]);
        return '';
    },
    channelRenderer: function (v) {
        var u = channel(v.navigationEndpoint), n = txt(v.title);
        return u && n ? '<p>' + link(u, '<b>' + esc(n) + '</b>') + ' <span class=g>' + esc(info([txt(v.videoCountText), txt(v.subscriberCountText)])) + '</span></p>' : '';
    }
};
KINDS.videoRenderer = KINDS.gridVideoRenderer = KINDS.compactVideoRenderer = KINDS.playlistVideoRenderer = function (v) {
    var by = v.ownerText || v.shortBylineText;
    return item(v.videoId, txt(v.title), txt(by), channel(by), [txt(v.shortViewCountText || v.viewCountText), txt(v.publishedTimeText), txt(v.lengthText)]);
};
function list(o) {
    var r = '', p;
    if (!o || typeof o !== 'object') return r;
    if (Array.isArray(o)) for (p = 0; p < o.length; p++) r += list(o[p]);
    else for (p in o) r += KINDS[p] ? KINDS[p](o[p]) : list(o[p]);
    return r;
}

var m = /^[^?#]*\/watch\?(?:[^#]*&)?v=([\w-]{11})/.exec(url), s = /^https?:\/\/[^\/]+\/shorts\/([\w-]{11})(?:[\/?#]|$)/.exec(url), q = /[?&]search_query=([^&#]*)/.exec(url), body, title, words = '';
try { words = q ? decodeURIComponent(q[1].replace(/\+/g, ' ')) : ''; } catch (e) {}
if (m) {
    var first = one(d, 'videoPrimaryInfoRenderer'), second = one(d, 'videoSecondaryInfoRenderer');
    if (!first || !second) return '';
    title = txt(first.title);
    var owner = one(second, 'videoOwnerRenderer') || {}, views = one(first, 'videoViewCountRenderer') || {};
    seen[m[1]] = 1;
    body = '<div class=p><div class=m><iframe width=640 height=360 src="' + YT + '/embed/' + m[1] + '"></iframe><h1>' + esc(title) + '</h1><p>' +
        link(channel(owner.navigationEndpoint), '<b>' + esc(txt(owner.title)) + '</b>') + ' <span class=g>' + esc(info([txt(owner.subscriberCountText), txt(views.viewCount), txt(first.dateText)])) +
        '</span></p><p>' + about(second.attributedDescription || second.description) + '</p></div><div class=l>' + list(one(d, 'secondaryResults')) + '</div></div>';
} else if (s) {
    // (un corto: sus datos van en lo que se pinta encima del vídeo y en el panel de su descripción; los siguientes no vienen)
    var name = one(d, 'shortsVideoTitleViewModel'), bar = one(d, 'reelChannelBarViewModel') || {}, head = one(d, 'videoDescriptionHeaderRenderer') || {}, more = one(d, 'expandableVideoDescriptionBodyRenderer') || {};
    title = txt((name && name.text) || head.title);
    if (!title) return '';
    body = '<iframe width=270 height=480 src="' + YT + '/embed/' + s[1] + '"></iframe><h1>' + esc(title) + '</h1><p>' +
        link(channel(bar).replace(/\/shorts$/, ''), '<b>' + esc(txt(head.channel) || txt(bar.channelName)) + '</b>') + ' <span class=g>' + esc(info([txt(head.views), txt(head.publishDate)])) +
        '</span></p><p>' + about(more.attributedDescriptionBodyText || more.descriptionBodyText) + '</p>';
} else {
    var meta = one(d, 'channelMetadataRenderer') || one(d, 'playlistMetadataRenderer');
    title = words || (meta && meta.title) || '';
    body = words || !title ? '' : '<h1>' + esc(title) + '</h1>';
    if (meta && meta.vanityChannelUrl) {
        var base = esc(meta.vanityChannelUrl.replace(/^http:/, 'https:'));
        body += '<p><a class=f href="' + base + '/videos">' + esc(t.videos) + '</a> - <a class=f href="' + base + '/playlists">' + esc(t.playlists) + '</a></p>';
    }
    body += list(d.contents);
    if (shorts) body += '<h1>Shorts</h1>' + shorts;
    // (la portada, sin cuenta ni historial, no trae vídeos: se dice, y para eso está el buscador)
    if (!count) {
        if (!/^https?:\/\/[^\/]+\/?([?#].*)?$/.test(url)) return '';
        body += '<p>' + esc(t.home) + '</p>';
    }
}
var full = url.replace(/#.*$/, '');
full += (full.indexOf('?') < 0 ? '?' : '&') + t.mark;
return '<!DOCTYPE html><html><head><meta charset=utf-8><title>' + (title ? esc(title) + ' - ' : '') + 'YouTube</title><style>' +
    'body{font:14px Arial,sans-serif;margin:8px 12px;color:#0f0f0f;background:#fff}h1{font-size:20px;margin:10px 0}a{color:inherit;text-decoration:none}a:hover{text-decoration:underline}' +
    '.b{display:flex;flex-wrap:wrap;align-items:center;margin-bottom:10px;border-bottom:1px solid #ddd;padding-bottom:8px}.b form{margin:0 16px}.r{font-size:18px;color:#c00}' +
    '.v{display:flex;margin:0 0 8px}.v img{display:block;margin-right:8px;background:#eee}.i{flex:1;min-width:0}.g{color:#606060;font-size:12px}' +
    '.p{display:flex;flex-wrap:wrap}.m{width:640px;margin-right:20px}.l{flex:1;min-width:260px}.l img{width:120px;height:68px}.f{color:#065fd4}</style></head><body><div class=b><a class=r href="' + YT + '/"><b>YouTube</b></a>' +
    '<form action="' + YT + '/results"><input name=search_query size=36 value="' + esc(words) + '"> <input type=submit value="' + esc(t.search) + '"></form>' +
    '<a class=f href="' + esc(full) + '">' + esc(t.full) + '</a></div>' + body + '</body></html>';
})

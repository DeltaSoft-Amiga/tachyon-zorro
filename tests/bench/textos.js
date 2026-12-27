// Banco de textos y expresiones regulares, con lo que hacen los scripts de las páginas. ESCALA (global, 1 si no está)
// divide las vueltas: el Amiga con 10. Con el qjs de QuickJS, con node --jitless, o desde
// un programa de Dash con js_evaluar (poniendo antes print = console.log).
var ESC = typeof ESCALA == "undefined" ? 1 : ESCALA, RES = [];
var reloj = typeof ticks == "function" ? ticks : typeof performance != "undefined" && performance.now ? function () { return performance.now(); } : Date.now;
function T(nombre, n, f) {
    n = Math.max(1, Math.round(n / ESC));
    var t = reloj(), r;
    for (var i = 0; i < n; i++) r = f(i);
    t = reloj() - t;
    RES.push([nombre, t]);
    print("BANCO " + nombre + " " + t.toFixed(1) + " ms (" + String(r).slice(0, 30) + ")");
}
var lorem = "Lorem ipsum dolor sit amet, consectetur adipiscing elit, sed do eiusmod tempor incididunt ut labore 1234 et dolore magna aliqua. ";
var largo = lorem.repeat(40);                       // 5 KB
var htmlt = '<div class="caja uno dos" id="x1"><a href="https://ejemplo.org/ruta/a?b=1&c=2">Enlace &amp; cosa</a><img src="a.png" width="10"></div>\n'.repeat(30);
var codigo = "function foo(a, b) { var x = a + b * 12.5; if (x > 10) { return 'hola' + x; } // comentario\n  return null; }\n".repeat(30);
var ancho = "Año nuevo — “comillas” y más texto… ".repeat(60);
var clases = "btn btn-primary  js-foo is-active col-md-6 d-flex";
var url = "https://www.ejemplo.com:8080/ruta/larga/hasta/aqui.html?uno=1&dos=dos%20palabras&tres=#ancla";

var JOIN = [], OBJ = [];
for (var i = 0; i < 2000; i++) JOIN.push("palabra" + (i * 7919 % 2003));
for (var i = 0; i < 300; i++) OBJ.push({id: i, nombre: "elemento " + i, etiquetas: ["a", "b\nc"], valor: i / 4, activo: i % 2 == 0, dentro: {x: null, y: "ñ" + i}});
var JS1 = JSON.stringify(OBJ);

// --- expresiones regulares
T("re test literal lejos", 4000, function () { return /https?:\/\//.test(largo); });
T("re test ancla ^", 200000, function () { return /^(?:foo|bar|baz)-/.test(largo); });
T("re test corto (tipo)", 200000, function (i) { return /^(?:input|select|textarea|button)$/i.test(i & 1 ? "DIV" : "input"); });
T("re trim /^\\s+|\\s+$/g", 40000, function () { return "   hola que tal   ".replace(/^\s+|\s+$/g, ""); });
T("re trim final largo", 400, function () { return largo.replace(/\s+$/, "").length; });
T("re camelCase", 100000, function () { return "background-color-top".replace(/-([a-z])/g, function (m, c) { return c.toUpperCase(); }); });
T("re escapar html", 6000, function () { return htmlt.slice(0, 600).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;").length; });
T("re escapar con mapa", 6000, function () { return htmlt.slice(0, 600).replace(/[&<>"']/g, function (c) { return "&#" + c.charCodeAt(0) + ";"; }).length; });
T("re split /\\s+/", 40000, function () { return clases.split(/\s+/).length; });
T("re split , texto", 400, function () { return largo.split(/[,.]\s*/).length; });
T("re match palabras g", 400, function () { return largo.match(/\w+/g).length; });
T("re match numeros g", 1000, function () { return largo.match(/\d+/g).length; });
T("re exec con grupos", 60000, function () { return /^(\w+):\/\/([^\/:]+)(?::(\d+))?(\/[^?#]*)?(\?[^#]*)?(#.*)?$/.exec(url)[2]; });
T("re exec bucle atributos", 300, function () { var r = /([\w-]+)="([^"]*)"/g, m, n = 0; while ((m = r.exec(htmlt))) n += m[2].length; return n; });
T("re tokens de codigo", 100, function () { var r = /\/\/.*|'(?:[^'\\]|\\.)*'|\b(?:function|return|if|var|null)\b|\d+(?:\.\d+)?|[A-Za-z_$][\w$]*|[{}()\[\];,+*\/<>=-]/g, m, n = 0; while ((m = r.exec(codigo))) n++; return n; });
T("re .* por linea", 200, function () { return codigo.replace(/^.*return.*$/gm, "").length; });
T("re perezosa .*?", 300, function () { return htmlt.replace(/<a.*?<\/a>/g, "").length; });
T("re texto ancho", 400, function () { return ancho.replace(/[^\x00-\x7f]+/g, "").length; });
T("re new RegExp igual", 40000, function () { return new RegExp("(?:^|\\s)" + "is-active" + "(?!\\S)").test(clases); });
T("re search", 4000, function () { return largo.search(/magna/); });
T("re i sin mayusculas", 1000, function () { return /ALIQUA\. $/i.test(largo); });

// --- textos
T("tx s += c (20 K)", 40, function () { var s = ""; for (var i = 0; i < 20000; i++) s += "ab"; return s.length; });
T("tx s += numero", 40, function () { var s = ""; for (var i = 0; i < 5000; i++) s += i; return s.length; });
T("tx plantillas", 40, function () { var n = 0; for (var i = 0; i < 5000; i++) n += `<li class="${i}">texto ${i} de ${n}</li>`.length; return n; });
T("tx charCodeAt", 20, function () { var h = 0; for (var i = 0; i < largo.length; i++) h = (h * 31 + largo.charCodeAt(i)) | 0; return h; });
T("tx s[i]", 20, function () { var n = 0; for (var i = 0; i < largo.length; i++) if (largo[i] === "e") n++; return n; });
T("tx charAt", 20, function () { var n = 0; for (var i = 0; i < largo.length; i++) if (largo.charAt(i) == "e") n++; return n; });
T("tx indexOf lejos", 10000, function () { return largo.indexOf("no esta"); });
T("tx indexOf comun", 10000, function () { return largo.indexOf("dolore magnifica"); });
T("tx includes corto", 200000, function () { return clases.includes("active"); });
T("tx slice", 200000, function (i) { return largo.slice(i & 1023, (i & 1023) + 40).length; });
T("tx substring y ==", 200000, function (i) { return clases.substring(0, 3) === "btn"; });
T("tx split ' '", 40000, function () { return clases.split(" ").length; });
T("tx split ''", 400, function () { return largo.split("").length; });
T("tx join", 400, function () { return JOIN.join(" ").length; });
T("tx replace texto", 60000, function () { return url.replace("uno", "otro").length; });
T("tx replaceAll", 6000, function () { return htmlt.slice(0, 600).replaceAll("<", "&lt;").length; });
T("tx toLowerCase corto", 200000, function () { return "BUTTON".toLowerCase(); });
T("tx toLowerCase largo", 4000, function () { return largo.toLowerCase().length; });
T("tx toLowerCase ya lo es", 200000, function () { return "is-active".toLowerCase(); });
T("tx trim", 200000, function () { return "  hola  ".trim(); });
T("tx startsWith", 200000, function () { return url.startsWith("https:"); });
T("tx clave dinamica", 20, function () { var o = {}; for (var i = 0; i < 5000; i++) o["k" + (i % 500)] = i; return Object.keys(o).length; });
T("tx clave de slice", 20, function () { var o = {a: 1, uno: 2}, n = 0; for (var i = 0; i < 5000; i++) n += o[url.slice(45, 48)] ? 1 : 0; return n; });
T("tx comparar largos", 40000, function () { return (largo + "a") === (largo + "b"); });
T("tx ordenar textos", 20, function () { return JOIN.slice().sort()[3]; });
T("tx localeCompare", 40000, function (i) { return JOIN[i % 500].localeCompare(JOIN[(i * 7) % 500]); });
T("tx encodeURIComponent", 10000, function () { return encodeURIComponent(clases + "á").length; });
T("tx decodeURIComponent", 10000, function () { return decodeURIComponent("uno%20dos%20tres%C3%A1cuatro").length; });
T("tx parseInt / Number", 200000, function (i) { return parseInt("12px", 10) + Number("34"); });
T("tx numero a texto", 200000, function (i) { return String(i); });
T("json parse", 40, function () { return JSON.parse(JS1).length; });
T("json stringify", 40, function () { return JSON.stringify(OBJ).length; });
print("BANCO total " + RES.reduce(function (a, x) { return a + x[1]; }, 0).toFixed(0));

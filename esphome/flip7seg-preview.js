// Live preview of the flip 7-segment display for the ESPHome web_server page.
// Served as /0.js via web_server js_include (see packages/web-preview.yaml).
// Listens to the "Display segments" text sensor on /events and draws an SVG.
(function () {
  "use strict";
  var SENSOR_IDS = ["text_sensor/Display segments", "text_sensor-display_segments"];
  var NS = "http://www.w3.org/2000/svg";
  var W = 44, H = 76, T = 8, PITCH = 58;
  var COLOR_ON = "#ff3010", COLOR_OFF = "#320000", COLOR_UNKNOWN = "#555";

  // Horizontal / vertical segment polygons with pointed ends.
  function h(x, y, l) {
    var m = T / 2;
    return [[x, y + m], [x + m, y], [x + l - m, y], [x + l, y + m], [x + l - m, y + T], [x + m, y + T]];
  }
  function v(x, y, l) {
    var m = T / 2;
    return [[x + m, y], [x + T, y + m], [x + T, y + l - m], [x + m, y + l], [x, y + l - m], [x, y + m]];
  }
  // [bit in 0bPABCDEFG, polygon]
  var SEGMENTS = [
    [6, h(5, 0, 34)],   // A
    [5, v(36, 5, 33)],  // B
    [4, v(36, 38, 33)], // C
    [3, h(5, 68, 34)],  // D
    [2, v(0, 38, 33)],  // E
    [1, v(0, 5, 33)],   // F
    [0, h(5, 34, 34)],  // G
  ];

  var box, svg, digits = [];

  function el(name, attrs) {
    var e = document.createElementNS(NS, name);
    for (var k in attrs) e.setAttribute(k, attrs[k]);
    return e;
  }

  function build(n) {
    if (svg) box.removeChild(svg);
    var width = n * PITCH - (PITCH - W);
    svg = el("svg", { viewBox: "-8 -8 " + (width + 16) + " " + (H + 16), height: "70" });
    svg.appendChild(el("rect", { x: -8, y: -8, width: width + 16, height: H + 16, rx: 6, fill: "#000" }));
    digits = [];
    for (var d = 0; d < n; d++) {
      var g = el("g", { transform: "translate(" + d * PITCH + ",0)" });
      var polys = [];
      SEGMENTS.forEach(function (s) {
        var p = el("polygon", { points: s[1].map(function (q) { return q.join(","); }).join(" ") });
        polys.push([s[0], p]);
        g.appendChild(p);
      });
      svg.appendChild(g);
      digits.push(polys);
    }
    box.appendChild(svg);
  }

  function render(state) {
    if (typeof state !== "string") return;
    var parts = state.split("/");
    var n = parts[0].length / 2;
    if (!n || n !== Math.floor(n)) return;
    if (n !== digits.length) build(n);
    for (var d = 0; d < n; d++) {
      var seg = parseInt(parts[0].substr(2 * d, 2), 16);
      var known = parts[1] ? parseInt(parts[1].substr(2 * d, 2), 16) : 0x7f;
      digits[d].forEach(function (sp) {
        var bit = 1 << sp[0];
        sp[1].setAttribute("fill", !(known & bit) ? COLOR_UNKNOWN : (seg & bit) ? COLOR_ON : COLOR_OFF);
      });
    }
  }

  function mount() {
    box = document.createElement("div");
    box.style.cssText = "display:flex;align-items:center;gap:12px;padding:12px 16px;font-family:sans-serif";
    var label = document.createElement("span");
    label.textContent = "Display";
    box.appendChild(label);
    document.body.insertBefore(box, document.body.firstChild);
    build(4);

    var es = new EventSource("/events");
    es.addEventListener("state", function (e) {
      var d;
      try { d = JSON.parse(e.data); } catch (err) { return; }
      if (SENSOR_IDS.indexOf(d.name_id) < 0 && SENSOR_IDS.indexOf(d.id) < 0) return;
      render(d.state !== undefined ? d.state : d.value);
    });
  }

  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", mount);
  else mount();
})();

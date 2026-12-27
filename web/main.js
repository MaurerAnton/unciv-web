// Browser front end for the Unciv C++ WebAssembly port.
//
// All game rules live in src/models/. This script renders the odd-q hex map,
// tactical overlays, minimap, and management panels from the JSON returned by
// src/web/WebApi.cpp, and dispatches player actions back into the WASM module.

const SAVE_KEY = "unciv-cpp-save-v2";
const api = {};

let state = null;
let selectedUnitId = null;
let selectedCityIndex = 0;
let selectedTileCoords = null;
let hovered = null;
let reachableMap = new Map();       // "x,y" -> cost
let attackUnitTargets = new Map();  // "x,y" -> target object with preview
let attackCityTargets = new Map();  // "x,y" -> city target object with preview
let bombardTargets = new Map();     // "x,y" -> target object with preview
let cityBuyMode = false;
let cityCitizenMode = false;
let cityBombardMode = false;
let showYields = false;
let activeSubbar = null;            // null | "improvements" | "promotions"
let lastVictoryShown = "";

let camera = { x: 0, y: 0, size: 28 };
let dragging = false;
let dragged = false;
let dragFrom = null;
let minimapDragging = false;

const canvas = document.getElementById("map");
const ctx = canvas.getContext("2d");
const minimap = document.getElementById("minimap");
const mctx = minimap.getContext("2d");

const ERA_NAMES = [
  "Ancient Era", "Classical Era", "Medieval Era",
  "Renaissance Era", "Industrial Era", "Modern Era", "Future Era"
];

// ---------------------------------------------------------------- wasm -----

async function boot() {
  const module = await UncivModule({ locateFile: (file) => "./" + file });
  const wrap = (name, result, args) => module.cwrap(name, result, args || []);
  api.state = wrap("unciv_state", "string");
  api.newGame = wrap("unciv_new_game", "string", ["number"]);
  api.newGameEx = wrap("unciv_new_game_ex", "string", ["string", "string", "number", "number", "number", "number"]);
  api.nextTurn = wrap("unciv_next_turn", null);
  api.city = wrap("unciv_city", "string", ["number"]);
  api.constructions = wrap("unciv_constructions", "string", ["number"]);
  api.setProduction = wrap("unciv_set_production", "number", ["number", "string"]);
  api.buy = wrap("unciv_buy", "number", ["number", "string"]);
  api.moveUnit = wrap("unciv_move_unit", "number", ["number", "number", "number"]);
  api.reachableTiles = wrap("unciv_reachable_tiles", "string", ["number"]);
  api.doAction = wrap("unciv_do_action", "number", ["number", "string"]);
  api.workerImprovements = wrap("unciv_worker_improvements", "string", ["number"]);
  api.buildImprovement = wrap("unciv_build_improvement", "number", ["number", "string"]);
  api.unitPromotions = wrap("unciv_unit_promotions", "string", ["number"]);
  api.promoteUnit = wrap("unciv_promote_unit", "number", ["number", "string"]);
  api.attackTargets = wrap("unciv_attack_targets", "string", ["number"]);
  api.attack = wrap("unciv_attack", "number", ["number", "number"]);
  api.attackCity = wrap("unciv_attack_city", "number", ["number", "number", "number"]);
  api.cityBombardTargets = wrap("unciv_city_bombard_targets", "string", ["number"]);
  api.cityBombard = wrap("unciv_city_bombard", "number", ["number", "number"]);
  api.buyTile = wrap("unciv_buy_tile", "number", ["number", "number", "number"]);
  api.toggleTileWork = wrap("unciv_toggle_tile_work", "number", ["number", "number", "number"]);
  api.assignSpecialist = wrap("unciv_assign_specialist", "number", ["number", "string", "string", "number"]);
  api.toggleRaze = wrap("unciv_toggle_raze", "number", ["number"]);
  api.techs = wrap("unciv_techs", "string");
  api.chooseTech = wrap("unciv_choose_tech", "number", ["string"]);
  api.policies = wrap("unciv_policies", "string");
  api.adoptPolicy = wrap("unciv_adopt_policy", "number", ["string"]);
  api.pickGreatPerson = wrap("unciv_pick_great_person", "number", ["string"]);
  api.diplomacy = wrap("unciv_diplomacy", "string");
  api.diplomacyAction = wrap("unciv_diplomacy_action", "string", ["string"]);
  api.civilizations = wrap("unciv_civilizations", "string");
  api.difficulties = wrap("unciv_difficulties", "string");
  api.setDifficulty = wrap("unciv_set_difficulty", "number", ["string"]);
  api.save = wrap("unciv_save", "string");
  api.load = wrap("unciv_load", "string", ["string"]);
  api.continueGame = wrap("unciv_continue_game", "number");
  return module;
}

// ---------------------------------------------------------------- state ----

let tileLookup = new Map();

function keyXY(x, y) { return `${x},${y}`; }

function call(fn, ...args) {
  try {
    return fn(...args);
  } catch (err) {
    setHint("Action failed: " + err.message);
    return null;
  }
}

function json(fn, ...args) {
  const text = call(fn, ...args);
  if (!text) return null;
  try {
    return JSON.parse(text);
  } catch {
    return null;
  }
}

function rebuildLookups() {
  tileLookup.clear();
  if (!state || !state.tiles) return;
  for (const t of state.tiles) tileLookup.set(keyXY(t.x, t.y), t);
}

function refreshOverlays() {
  reachableMap.clear();
  attackUnitTargets.clear();
  attackCityTargets.clear();
  bombardTargets.clear();

  if (!state) return;
  if (selectedUnitId != null) {
    const u = unitById(selectedUnitId);
    if (!u || !u.mine) {
      selectedUnitId = null;
      activeSubbar = null;
    } else {
      const reach = json(api.reachableTiles, u.id) || [];
      for (const r of reach) reachableMap.set(keyXY(r.x, r.y), r.cost);
      const atk = json(api.attackTargets, u.id);
      if (atk) {
        for (const t of atk.units || []) attackUnitTargets.set(keyXY(t.x, t.y), t);
        for (const c of atk.cities || []) attackCityTargets.set(keyXY(c.x, c.y), c);
      }
    }
  }
  const city = (state.cities || [])[selectedCityIndex];
  if (city && cityBombardMode && city.canBombard) {
    const targets = json(api.cityBombardTargets, city.index) || [];
    for (const t of targets) bombardTargets.set(keyXY(t.x, t.y), t);
    if (!targets.length) cityBombardMode = false;
  }
}

function refresh(after) {
  const next = json(api.state);
  if (next) {
    state = next;
    rebuildLookups();
  }
  refreshOverlays();
  draw();
  drawMinimap();
  renderPanels();
  checkVictoryBanner();
  if (after) after();
}

function unitById(id) {
  return (state && state.units || []).find((u) => u.id === id) || null;
}

function tileAt(x, y) {
  return tileLookup.get(keyXY(x, y)) || null;
}

function playerCityAt(x, y) {
  return (state && state.cities || []).find((c) => c.x === x && c.y === y) || null;
}

function rivalCityAt(x, y) {
  return (state && state.rivalCities || []).find((c) => c.x === x && c.y === y) || null;
}

function oddQNeighbors(x, y) {
  const even = [
    [x + 1, y], [x + 1, y - 1], [x, y - 1],
    [x - 1, y - 1], [x - 1, y], [x, y + 1]
  ];
  const odd = [
    [x + 1, y + 1], [x + 1, y], [x, y - 1],
    [x - 1, y], [x - 1, y + 1], [x, y + 1]
  ];
  return (x & 1) === 0 ? even : odd;
}

// ---------------------------------------------------------------- board ----

const TERRAIN_COLOURS = {
  Ocean: "#11375b",
  Coast: "#1d5d92",
  Grassland: "#457d35",
  Plains: "#8e7e38",
  Desert: "#cdb16a",
  Tundra: "#82917a",
  Snow: "#d8e3ea",
  Hills: "#65743c",
  Mountain: "#5d554c",
};

const RESOURCE_CLASS_COLOR = {
  Bonus: "#22c55e",
  Strategic: "#ef4444",
  Luxury: "#f59e0b",
};

function terrainColour(tile) {
  return TERRAIN_COLOURS[tile.terrain] || "#4a4a4a";
}

// Odd-q flat-top hex geometry matching HexMath.cpp and TileMap.cpp.
function tileCenter(x, y) {
  const size = camera.size;
  const h = size * Math.sqrt(3);
  return {
    cx: size * 1.5 * x + size,
    cy: h * (y + 0.5 * (x & 1)) + h * 0.5,
  };
}

function hexVertex(cx, cy, size, i) {
  const angle = (Math.PI / 3) * i;
  return [cx + size * Math.cos(angle), cy + size * Math.sin(angle)];
}

function pixelToTile(px, py) {
  if (!state || !state.tiles) return null;
  const size = camera.size;
  const h = size * Math.sqrt(3);
  const approxX = Math.round((px - size) / (size * 1.5));
  const approxY = Math.round((py - h * 0.5) / h - 0.5 * (approxX & 1));
  let best = null;
  let bestDist = Infinity;
  for (let dx = -2; dx <= 2; dx++) {
    for (let dy = -2; dy <= 2; dy++) {
      const tile = tileAt(approxX + dx, approxY + dy);
      if (!tile) continue;
      const { cx, cy } = tileCenter(tile.x, tile.y);
      const d = (cx - px) * (cx - px) + (cy - py) * (cy - py);
      if (d < bestDist) {
        bestDist = d;
        best = tile;
      }
    }
  }
  return bestDist <= size * size ? best : null;
}

function hexPath(c, cx, cy, size) {
  c.beginPath();
  for (let i = 0; i < 6; i++) {
    const [vx, vy] = hexVertex(cx, cy, size, i);
    if (i === 0) c.moveTo(vx, vy);
    else c.lineTo(vx, vy);
  }
  c.closePath();
}

function shortLabel(text, maxLen = 3) {
  if (!text) return "";
  const clean = text.replace(/[^A-Za-z]/g, "");
  return clean.slice(0, maxLen).toUpperCase();
}

function drawFeatureArt(tile, cx, cy, size) {
  if (tile.terrain === "Mountain") {
    ctx.fillStyle = "#7a7066";
    ctx.beginPath();
    ctx.moveTo(cx, cy - size * 0.55);
    ctx.lineTo(cx + size * 0.48, cy + size * 0.35);
    ctx.lineTo(cx - size * 0.48, cy + size * 0.35);
    ctx.closePath();
    ctx.fill();
    ctx.fillStyle = "#e6edf3";
    ctx.beginPath();
    ctx.moveTo(cx, cy - size * 0.55);
    ctx.lineTo(cx + size * 0.17, cy - size * 0.22);
    ctx.lineTo(cx - size * 0.17, cy - size * 0.22);
    ctx.closePath();
    ctx.fill();
    return;
  }
  if (tile.terrain === "Hills") {
    ctx.strokeStyle = "rgba(0,0,0,.22)";
    ctx.lineWidth = Math.max(1, size * 0.08);
    ctx.beginPath();
    ctx.arc(cx, cy + size * 0.28, size * 0.42, Math.PI * 1.15, Math.PI * 1.85);
    ctx.stroke();
  }
  if (tile.feature === "Forest") {
    ctx.fillStyle = "rgba(22, 64, 28, .75)";
    for (const [ox, oy] of [[-0.25, -0.08], [0.22, -0.14], [0.0, 0.18]]) {
      const tx = cx + size * ox;
      const ty = cy + size * oy;
      ctx.beginPath();
      ctx.moveTo(tx, ty - size * 0.24);
      ctx.lineTo(tx + size * 0.17, ty + size * 0.14);
      ctx.lineTo(tx - size * 0.17, ty + size * 0.14);
      ctx.closePath();
      ctx.fill();
    }
  } else if (tile.feature === "Jungle") {
    ctx.fillStyle = "rgba(28, 96, 44, .72)";
    for (const [ox, oy] of [[-0.22, -0.12], [0.22, -0.05], [-0.04, 0.18]]) {
      ctx.beginPath();
      ctx.arc(cx + size * ox, cy + size * oy, size * 0.22, 0, Math.PI * 2);
      ctx.fill();
    }
  } else if (tile.feature === "Marsh") {
    ctx.fillStyle = "rgba(63, 98, 74, .65)";
    ctx.beginPath();
    ctx.ellipse(cx, cy + size * 0.05, size * 0.45, size * 0.22, 0, 0, Math.PI * 2);
    ctx.fill();
  } else if (tile.feature === "Oasis") {
    ctx.fillStyle = "#2ba0a8";
    ctx.beginPath();
    ctx.ellipse(cx, cy, size * 0.36, size * 0.24, 0, 0, Math.PI * 2);
    ctx.fill();
  } else if (tile.feature === "Flood Plains") {
    ctx.fillStyle = "rgba(116, 152, 74, .45)";
    ctx.beginPath();
    ctx.arc(cx, cy, size * 0.56, 0, Math.PI * 2);
    ctx.fill();
  }
}

function drawYieldPips(tile, cx, cy, size) {
  const y = tile.yields;
  if (!y) return;
  const pips = [];
  for (let i = 0; i < Math.min(5, y.food || 0); i++) pips.push("#6ed88c");
  for (let i = 0; i < Math.min(5, y.production || 0); i++) pips.push("#f59e56");
  for (let i = 0; i < Math.min(4, y.gold || 0); i++) pips.push("#f4c44e");
  for (let i = 0; i < Math.min(3, y.science || 0); i++) pips.push("#6bb5ff");
  for (let i = 0; i < Math.min(3, y.culture || 0); i++) pips.push("#c084fc");
  if (!pips.length) return;
  const r = Math.max(2, size * 0.09);
  const step = r * 2.3;
  const maxPerRow = Math.min(pips.length, 6);
  const startX = cx - ((maxPerRow - 1) * step) / 2;
  const baseY = cy + size * 0.42;
  for (let i = 0; i < Math.min(pips.length, 12); i++) {
    const row = Math.floor(i / 6);
    const col = i % 6;
    ctx.fillStyle = pips[i];
    ctx.beginPath();
    ctx.arc(startX + col * step, baseY - row * step, r, 0, Math.PI * 2);
    ctx.fill();
    ctx.strokeStyle = "rgba(0,0,0,.6)";
    ctx.lineWidth = 0.7;
    ctx.stroke();
  }
}

function draw() {
  const dpr = window.devicePixelRatio || 1;
  const width = canvas.clientWidth;
  const height = canvas.clientHeight;
  canvas.width = width * dpr;
  canvas.height = height * dpr;
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.clearRect(0, 0, width, height);

  if (!state) return;
  ctx.save();
  ctx.translate(camera.x, camera.y);

  const size = camera.size;
  const pad = size * 3;
  const visibleSet = [];

  // 1. Base terrain, features, improvements, resources, fog.
  for (const tile of state.tiles || []) {
    const { cx, cy } = tileCenter(tile.x, tile.y);
    if (cx + camera.x < -pad || cx + camera.x > width + pad) continue;
    if (cy + camera.y < -pad || cy + camera.y > height + pad) continue;
    visibleSet.push({ tile, cx, cy });

    hexPath(ctx, cx, cy, size);
    if (tile.unknown) {
      ctx.fillStyle = "#0a0e14";
      ctx.fill();
      ctx.strokeStyle = "rgba(255,255,255,.03)";
      ctx.lineWidth = 1;
      ctx.stroke();
      continue;
    }

    ctx.fillStyle = terrainColour(tile);
    ctx.fill();

    // Soft civilization territory tint.
    if (tile.owner && tile.ownerColor) {
      ctx.save();
      ctx.globalAlpha = 0.14;
      ctx.fillStyle = tile.ownerColor;
      ctx.fill();
      ctx.restore();
    }

    drawFeatureArt(tile, cx, cy, size);

    // Subtle hex grid lines.
    ctx.strokeStyle = "rgba(0,0,0,.32)";
    ctx.lineWidth = 1;
    hexPath(ctx, cx, cy, size);
    ctx.stroke();

    // Roads and railroads connecting adjacent road tiles.
    if (tile.hasRoad) {
      const nbs = oddQNeighbors(tile.x, tile.y);
      ctx.strokeStyle = tile.hasRailroad ? "#cbd5e1" : "#b89b72";
      ctx.lineWidth = tile.hasRailroad ? Math.max(2, size * 0.13) : Math.max(1.5, size * 0.09);
      let connected = false;
      for (const [nx, ny] of nbs) {
        const nb = tileAt(nx, ny);
        if (!nb || nb.unknown || !nb.hasRoad) continue;
        const nc = tileCenter(nx, ny);
        ctx.beginPath();
        ctx.moveTo(cx, cy);
        ctx.lineTo((cx + nc.cx) / 2, (cy + nc.cy) / 2);
        ctx.stroke();
        connected = true;
      }
      if (!connected) {
        ctx.beginPath();
        ctx.arc(cx, cy, size * 0.12, 0, Math.PI * 2);
        ctx.fillStyle = "#b89b72";
        ctx.fill();
      }
    }

    // Improvements & Ancient Ruins.
    if (tile.improvementType === "IMPROVEMENT_ANCIENT_RUINS") {
      ctx.fillStyle = "#f4c44e";
      ctx.strokeStyle = "#1c1917";
      ctx.lineWidth = 1.5;
      ctx.beginPath();
      ctx.arc(cx, cy, size * 0.34, 0, Math.PI * 2);
      ctx.fill();
      ctx.stroke();
      ctx.fillStyle = "#1c1917";
      ctx.font = `700 ${Math.max(9, Math.round(size * 0.42))}px serif`;
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      ctx.fillText("?", cx, cy + 1);
    } else if (tile.improvement) {
      const impGlyph = tile.improvement === "Farm" ? "\u2618"
                     : tile.improvement === "Mine" ? "\u26CF"
                     : tile.improvement === "Fort" ? "\u26E8"
                     : tile.improvement === "Trading Post" ? "$"
                     : tile.improvement === "Lumber Mill" ? "\u2692"
                     : "\u2692";
      ctx.fillStyle = "rgba(255,255,255,.88)";
      ctx.font = `${Math.max(10, Math.round(size * 0.48))}px sans-serif`;
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      ctx.fillText(impGlyph, cx - size * 0.28, cy - size * 0.25);
    }

    // Resource badge.
    if (tile.resource) {
      const col = RESOURCE_CLASS_COLOR[tile.resourceClass] || "#e2e8f0";
      const rx = cx + size * 0.32;
      const ry = cy - size * 0.32;
      ctx.fillStyle = "rgba(12,16,22,.85)";
      ctx.strokeStyle = col;
      ctx.lineWidth = 1.5;
      ctx.beginPath();
      ctx.arc(rx, ry, Math.max(6, size * 0.24), 0, Math.PI * 2);
      ctx.fill();
      ctx.stroke();
      ctx.fillStyle = col;
      ctx.font = `700 ${Math.max(7, Math.round(size * 0.24))}px sans-serif`;
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      ctx.fillText(shortLabel(tile.resource, 2), rx, ry + 0.5);
    }

    if (showYields && size >= 18) drawYieldPips(tile, cx, cy, size);

    // Fog of war shroud for explored-but-unseen tiles.
    if (!tile.visible) {
      hexPath(ctx, cx, cy, size);
      ctx.fillStyle = "rgba(6, 10, 16, .48)";
      ctx.fill();
    }
  }

  // 2. Crisp outer civilization borders (draw only edges bordering another owner).
  // Edge index mapping for flat-top hex vertices (0..5 at 0,60,120,180,240,300 deg):
  // Neighbor order in oddQNeighbors:
  //   even: [0:(+1,0) SE, 1:(+1,-1) NE, 2:(0,-1) N, 3:(-1,-1) NW, 4:(-1,0) SW, 5:(0,+1) S]
  //   odd:  [0:(+1,+1) SE, 1:(+1,0) NE, 2:(0,-1) N, 3:(-1,0) NW, 4:(-1,+1) SW, 5:(0,+1) S]
  // Vertex angles: v0=0°(E), v1=60°(SE), v2=120°(SW), v3=180°(W), v4=240°(NW), v5=300°(NE).
  // So edge between v0-v1 faces SE (nb 0), v5-v0 faces NE (nb 1), v4-v5 faces N (nb 2),
  // v3-v4 faces NW (nb 3), v2-v3 faces SW (nb 4), v1-v2 faces S (nb 5)!
  const nbEdgeVerts = [[0, 1], [5, 0], [4, 5], [3, 4], [2, 3], [1, 2]];
  for (const { tile, cx, cy } of visibleSet) {
    if (tile.unknown || !tile.owner || !tile.ownerColor) continue;
    const nbs = oddQNeighbors(tile.x, tile.y);
    ctx.strokeStyle = tile.ownerColor;
    ctx.lineWidth = Math.max(2, size * 0.11);
    ctx.lineCap = "round";
    for (let i = 0; i < 6; i++) {
      const nb = tileAt(nbs[i][0], nbs[i][1]);
      if (nb && !nb.unknown && nb.owner === tile.owner) continue;
      const [a, b] = nbEdgeVerts[i];
      const [x1, y1] = hexVertex(cx, cy, size * 0.96, a);
      const [x2, y2] = hexVertex(cx, cy, size * 0.96, b);
      ctx.beginPath();
      ctx.moveTo(x1, y1);
      ctx.lineTo(x2, y2);
      ctx.stroke();
    }
  }

  // 3. City overlays (worked tiles, next expansion tile, buyable tiles, bombard targets).
  const activeCity = (state.cities || [])[selectedCityIndex];
  const cityTabActive = document.querySelector('#tabs button[data-tab="city"]').classList.contains("active");
  if (activeCity && (cityTabActive || cityBuyMode || cityCitizenMode || cityBombardMode)) {
    if (activeCity.nextTile) {
      const nc = tileCenter(activeCity.nextTile.x, activeCity.nextTile.y);
      ctx.save();
      ctx.setLineDash([4, 3]);
      ctx.strokeStyle = "#c084fc";
      ctx.lineWidth = 2;
      hexPath(ctx, nc.cx, nc.cy, size * 0.88);
      ctx.stroke();
      ctx.restore();
    }
    if (cityTabActive || cityCitizenMode) {
      for (const wt of activeCity.workableTiles || []) {
        const wc = tileCenter(wt.x, wt.y);
        if (wt.worked) {
          ctx.fillStyle = "#22c55e";
          ctx.strokeStyle = "#062b14";
          ctx.lineWidth = 1.5;
          ctx.beginPath();
          ctx.arc(wc.cx, wc.cy + size * 0.48, Math.max(4, size * 0.18), 0, Math.PI * 2);
          ctx.fill();
          ctx.stroke();
        } else if (cityCitizenMode) {
          ctx.strokeStyle = "rgba(110, 216, 140, .55)";
          ctx.lineWidth = 1.5;
          hexPath(ctx, wc.cx, wc.cy, size * 0.85);
          ctx.stroke();
        }
      }
    }
    if (cityBuyMode) {
      for (const bt of activeCity.buyableTiles || []) {
        const bc = tileCenter(bt.x, bt.y);
        hexPath(ctx, bc.cx, bc.cy, size * 0.9);
        ctx.fillStyle = bt.affordable ? "rgba(244, 196, 78, .22)" : "rgba(148, 163, 184, .12)";
        ctx.fill();
        ctx.strokeStyle = bt.affordable ? "#f4c44e" : "#64748b";
        ctx.lineWidth = 2;
        ctx.stroke();
        ctx.fillStyle = bt.affordable ? "#fef08a" : "#94a3b8";
        ctx.font = `700 ${Math.max(9, Math.round(size * 0.36))}px sans-serif`;
        ctx.textAlign = "center";
        ctx.textBaseline = "middle";
        ctx.fillText(`$${bt.cost}`, bc.cx, bc.cy);
      }
    }
    if (cityBombardMode) {
      for (const t of bombardTargets.values()) {
        const tc = tileCenter(t.x, t.y);
        hexPath(ctx, tc.cx, tc.cy, size * 0.92);
        ctx.fillStyle = "rgba(239, 68, 68, .25)";
        ctx.fill();
        ctx.strokeStyle = "#f87171";
        ctx.lineWidth = 2.5;
        ctx.stroke();
      }
    }
  }

  // 4. Unit movement range & attackable target highlights.
  if (selectedUnitId != null) {
    for (const k of reachableMap.keys()) {
      const [rx, ry] = k.split(",").map(Number);
      const rc = tileCenter(rx, ry);
      hexPath(ctx, rc.cx, rc.cy, size * 0.92);
      ctx.fillStyle = "rgba(96, 165, 250, .15)";
      ctx.fill();
      ctx.strokeStyle = "rgba(125, 211, 252, .75)";
      ctx.lineWidth = 1.8;
      ctx.stroke();
    }
    for (const mapObj of [attackUnitTargets, attackCityTargets]) {
      for (const t of mapObj.values()) {
        const tc = tileCenter(t.x, t.y);
        hexPath(ctx, tc.cx, tc.cy, size * 0.92);
        ctx.fillStyle = "rgba(239, 68, 68, .25)";
        ctx.fill();
        ctx.strokeStyle = "#f87171";
        ctx.lineWidth = 2.5;
        ctx.stroke();
      }
    }
  }

  // 5. Hovered / selected tile outline.
  if (selectedTileCoords) {
    const sc = tileCenter(selectedTileCoords.x, selectedTileCoords.y);
    ctx.strokeStyle = "rgba(255,255,255,.55)";
    ctx.lineWidth = 1.8;
    hexPath(ctx, sc.cx, sc.cy, size * 0.95);
    ctx.stroke();
  }
  if (hovered) {
    const hc = tileCenter(hovered.x, hovered.y);
    ctx.strokeStyle = "#ffffff";
    ctx.lineWidth = 2;
    hexPath(ctx, hc.cx, hc.cy, size);
    ctx.stroke();
  }

  // 6. Cities (player + explored rivals).
  const allCities = [
    ...(state.cities || []).map((c) => ({ ...c, isPlayerCity: true })),
    ...(state.rivalCities || []).map((c) => ({ ...c, isPlayerCity: false })),
  ];
  for (const city of allCities) {
    const { cx, cy } = tileCenter(city.x, city.y);
    if (cx + camera.x < -80 || cx + camera.x > width + 80) continue;
    if (cy + camera.y < -80 || cy + camera.y > height + 80) continue;

    // City hex emblem.
    ctx.fillStyle = city.color || "#3b82f6";
    ctx.strokeStyle = "#0b0e12";
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.arc(cx, cy, size * 0.42, 0, Math.PI * 2);
    ctx.fill();
    ctx.stroke();

    // Nameplate pill above city hex.
    const fontPx = Math.max(10, Math.round(size * 0.38));
    ctx.font = `700 ${fontPx}px sans-serif`;
    const label = `${city.capital ? "\u2605 " : ""}${city.name}`;
    const textW = ctx.measureText(label).width;
    const pillW = Math.max(size * 1.9, textW + 30);
    const pillH = Math.max(18, size * 0.65);
    const px = cx - pillW / 2;
    const py = cy - size * 0.95;

    ctx.fillStyle = "rgba(14, 18, 26, .92)";
    ctx.strokeStyle = city.color || "#3b82f6";
    ctx.lineWidth = city.atWar ? 2.2 : 1.6;
    ctx.beginPath();
    if (ctx.roundRect) ctx.roundRect(px, py, pillW, pillH, 5);
    else ctx.rect(px, py, pillW, pillH);
    ctx.fill();
    ctx.stroke();

    // Population circle.
    ctx.fillStyle = city.color || "#3b82f6";
    ctx.beginPath();
    ctx.arc(px + 9, py + pillH / 2, 7.5, 0, Math.PI * 2);
    ctx.fill();
    ctx.fillStyle = "#fff";
    ctx.font = `700 10px sans-serif`;
    ctx.textAlign = "center";
    ctx.textBaseline = "middle";
    ctx.fillText(String(city.population || 1), px + 9, py + pillH / 2 + 0.5);

    // City name + strength.
    ctx.fillStyle = "#f8fafc";
    ctx.font = `600 ${fontPx}px sans-serif`;
    ctx.textAlign = "left";
    ctx.fillText(label, px + 20, py + pillH / 2 + 0.5);

    // City strength shield on right edge of pill.
    ctx.fillStyle = "#cbd5e1";
    ctx.font = `700 10px sans-serif`;
    ctx.textAlign = "right";
    ctx.fillText(`\u26E8${city.strength}`, px + pillW - 4, py + pillH / 2 + 0.5);

    // City health bar when damaged.
    if (city.health < city.maxHealth) {
      const ratio = Math.max(0, city.health / city.maxHealth);
      ctx.fillStyle = "#111";
      ctx.fillRect(px + 2, py + pillH + 1, pillW - 4, 4);
      ctx.fillStyle = ratio > 0.5 ? "#22c55e" : ratio > 0.25 ? "#eab308" : "#ef4444";
      ctx.fillRect(px + 2, py + pillH + 1, (pillW - 4) * ratio, 4);
    }

    // Bombard indicator badge for player cities with targets in range.
    if (city.isPlayerCity && city.canBombard) {
      ctx.fillStyle = "#dc2626";
      ctx.beginPath();
      ctx.arc(px + pillW + 2, py + 2, 7, 0, Math.PI * 2);
      ctx.fill();
      ctx.fillStyle = "#fff";
      ctx.font = "700 9px sans-serif";
      ctx.textAlign = "center";
      ctx.fillText("!", px + pillW + 2, py + 2.5);
    }
  }

  // 7. Units last so they always stand out clearly.
  for (const unit of state.units || []) {
    const { cx, cy } = tileCenter(unit.x, unit.y);
    if (cx + camera.x < -50 || cx + camera.x > width + 50) continue;
    if (cy + camera.y < -50 || cy + camera.y > height + 50) continue;

    const selected = unit.id === selectedUnitId;
    const spent = unit.mine && unit.movesLeft <= 0 && unit.attacksLeft <= 0;

    ctx.save();
    if (spent && !selected) ctx.globalAlpha = 0.72;

    const r = size * 0.48;
    ctx.fillStyle = unit.color || (unit.mine ? "#3b82f6" : "#dc2626");
    ctx.strokeStyle = selected ? "#fde047" : (unit.atWar ? "#fca5a5" : "#0b0e12");
    ctx.lineWidth = selected ? 3 : 1.8;

    ctx.beginPath();
    if (unit.category === "civilian") {
      // Diamond for civilians (Settler, Worker, Great People).
      ctx.moveTo(cx, cy - r * 1.05);
      ctx.lineTo(cx + r * 1.05, cy);
      ctx.lineTo(cx, cy + r * 1.05);
      ctx.lineTo(cx - r * 1.05, cy);
      ctx.closePath();
    } else if (unit.category === "siege") {
      ctx.rect(cx - r * 0.85, cy - r * 0.85, r * 1.7, r * 1.7);
    } else if (unit.category === "ranged") {
      // Hexagon token for ranged units.
      for (let i = 0; i < 6; i++) {
        const a = (Math.PI / 3) * i - Math.PI / 2;
        const vx = cx + r * Math.cos(a);
        const vy = cy + r * Math.sin(a);
        if (i === 0) ctx.moveTo(vx, vy); else ctx.lineTo(vx, vy);
      }
      ctx.closePath();
    } else {
      ctx.arc(cx, cy, r, 0, Math.PI * 2);
    }
    ctx.fill();
    ctx.stroke();

    ctx.fillStyle = unit.secondaryColor || "#ffffff";
    ctx.font = `700 ${Math.max(8, Math.round(size * 0.38))}px sans-serif`;
    ctx.textAlign = "center";
    ctx.textBaseline = "middle";
    ctx.fillText(shortUnitName(unit), cx, cy + 0.5);

    // Health bar underneath damaged units.
    if (unit.health < unit.maxHealth) {
      const ratio = Math.max(0, unit.health / unit.maxHealth);
      const bw = size * 0.9;
      ctx.fillStyle = "#0a0e14";
      ctx.fillRect(cx - bw / 2, cy + r + 2, bw, 4);
      ctx.fillStyle = ratio > 0.55 ? "#22c55e" : ratio > 0.25 ? "#eab308" : "#ef4444";
      ctx.fillRect(cx - bw / 2, cy + r + 2, bw * ratio, 4);
    }

    // Moves ready dot / fortified shield / promotion star.
    if (unit.mine && unit.movesLeft > 0) {
      ctx.fillStyle = "#fde047";
      ctx.beginPath();
      ctx.arc(cx + r * 0.82, cy + r * 0.72, Math.max(3, size * 0.13), 0, Math.PI * 2);
      ctx.fill();
    }
    if (unit.fortified) {
      ctx.fillStyle = "#e2e8f0";
      ctx.font = `700 ${Math.max(8, Math.round(size * 0.34))}px sans-serif`;
      ctx.fillText("\u26E8", cx - r * 0.85, cy - r * 0.7);
    }
    if (unit.mine && unit.canPromote) {
      ctx.fillStyle = "#fde047";
      ctx.font = `700 ${Math.max(10, Math.round(size * 0.42))}px sans-serif`;
      ctx.fillText("\u2605", cx + r * 0.85, cy - r * 0.75);
    }
    ctx.restore();
  }

  ctx.restore();
}

function drawMinimap() {
  if (!state || !state.mapWidth || !state.mapHeight) return;
  const mw = minimap.width;
  const mh = minimap.height;
  mctx.fillStyle = "#070a0e";
  mctx.fillRect(0, 0, mw, mh);

  const sx = mw / state.mapWidth;
  const sy = mh / state.mapHeight;

  for (const tile of state.tiles || []) {
    if (tile.unknown) continue;
    mctx.fillStyle = tile.ownerColor || terrainColour(tile);
    mctx.fillRect(tile.x * sx, tile.y * sy, Math.ceil(sx), Math.ceil(sy));
    if (!tile.visible) {
      mctx.fillStyle = "rgba(0,0,0,.35)";
      mctx.fillRect(tile.x * sx, tile.y * sy, Math.ceil(sx), Math.ceil(sy));
    }
  }
  for (const c of [...(state.cities || []), ...(state.rivalCities || [])]) {
    mctx.fillStyle = "#fff";
    mctx.fillRect(c.x * sx - 1.5, c.y * sy - 1.5, 4, 4);
  }

  // Camera viewport box.
  const worldW = state.mapWidth * camera.size * 1.5 + camera.size;
  const worldH = state.mapHeight * camera.size * Math.sqrt(3) + camera.size;
  const vx = (-camera.x / worldW) * mw;
  const vy = (-camera.y / worldH) * mh;
  const vw = (canvas.clientWidth / worldW) * mw;
  const vh = (canvas.clientHeight / worldH) * mh;
  mctx.strokeStyle = "rgba(255,255,255,.85)";
  mctx.lineWidth = 1.2;
  mctx.strokeRect(vx, vy, vw, vh);
}

function shortUnitName(unit) {
  const name = unit.name || "?";
  const parts = name.split(" ");
  if (parts.length > 1 && parts[0] === "Great") return "G" + parts[1][0].toUpperCase();
  if (parts.length > 1) return (parts[0][0] + parts[1].slice(0, 2)).toUpperCase();
  return name.slice(0, 3).toUpperCase();
}

function centreOn(x, y) {
  const { cx, cy } = tileCenter(x, y);
  camera.x = canvas.clientWidth / 2 - cx;
  camera.y = canvas.clientHeight / 2 - cy;
}

// ------------------------------------------------------------- clicking ----

function onClick(event) {
  if (!state) return;
  if (dragged) { dragged = false; return; }
  const rect = canvas.getBoundingClientRect();
  const tile = pixelToTile(event.clientX - rect.left - camera.x, event.clientY - rect.top - camera.y);
  if (!tile) return;

  selectedTileCoords = { x: tile.x, y: tile.y };
  const k = keyXY(tile.x, tile.y);

  // City buy-tile mode.
  const activeCity = (state.cities || [])[selectedCityIndex];
  if (cityBuyMode && activeCity) {
    const ok = call(api.buyTile, activeCity.index, tile.x, tile.y);
    if (ok) {
      setHint(`Purchased tile (${tile.x}, ${tile.y}) for ${activeCity.name}.`);
      refresh();
      return;
    }
  }

  // City bombard mode.
  if (cityBombardMode && activeCity && bombardTargets.has(k)) {
    const target = bombardTargets.get(k);
    if (call(api.cityBombard, activeCity.index, target.id)) {
      cityBombardMode = false;
      hideBattlePreview();
      setHint(`${activeCity.name} bombarded ${target.name}!`);
      refresh();
      return;
    }
  }

  // City citizen management mode.
  if (cityCitizenMode && activeCity && tile.mine && !tile.city) {
    if (call(api.toggleTileWork, activeCity.index, tile.x, tile.y)) {
      refresh();
      return;
    }
  }

  // Check if selected unit is attacking an enemy unit or enemy city on this tile.
  if (selectedUnitId != null) {
    const unit = unitById(selectedUnitId);
    if (unit && unit.mine) {
      if (attackUnitTargets.has(k)) {
        const target = attackUnitTargets.get(k);
        hideBattlePreview();
        if (call(api.attack, unit.id, target.id)) {
          setHint(`${unit.name} attacked ${target.name}!`);
          refresh();
          return;
        }
      }
      if (attackCityTargets.has(k)) {
        const cTarget = attackCityTargets.get(k);
        hideBattlePreview();
        if (call(api.attackCity, unit.id, cTarget.x, cTarget.y)) {
          setHint(`${unit.name} besieged ${cTarget.name}!`);
          refresh();
          return;
        }
      }
    }
  }

  // Clicking one of our own units selects it.
  const standing = (state.units || []).filter((u) => u.x === tile.x && u.y === tile.y);
  const mine = standing.find((u) => u.mine);
  if (mine) {
    cityBuyMode = false;
    cityCitizenMode = false;
    cityBombardMode = false;
    selectUnit(mine.id);
    showTab("tile");
    renderTilePanel(tile);
    return;
  }

  // Clicking one of our own cities opens the City panel.
  const myCity = playerCityAt(tile.x, tile.y);
  if (myCity) {
    selectedCityIndex = myCity.index;
    selectedUnitId = null;
    activeSubbar = null;
    cityBuyMode = false;
    cityCitizenMode = false;
    cityBombardMode = false;
    refreshOverlays();
    showTab("city");
    renderCities();
    renderUnitBar();
    draw();
    return;
  }

  // Clicking a neutral rival unit/city while a combat unit is selected hints about war.
  if (selectedUnitId != null) {
    const unit = unitById(selectedUnitId);
    if (unit && unit.mine) {
      const foreignUnit = standing.find((u) => !u.mine);
      const foreignCity = rivalCityAt(tile.x, tile.y);
      if ((foreignUnit && !foreignUnit.atWar) || (foreignCity && !foreignCity.atWar)) {
        const civ = foreignUnit ? foreignUnit.ownerCiv : foreignCity.owner;
        setHint(`We are at peace with ${civ}. Open the Diplo tab to declare war first.`);
        renderTilePanel(tile);
        return;
      }
      if (foreignUnit && foreignUnit.atWar && !attackUnitTargets.has(k)) {
        if (unit.mustSetUp && !unit.setUp) {
          setHint(`${unit.name} must set up before firing a ranged attack.`);
        } else {
          // Walk towards the enemy if not yet in range.
          walkTo(unit.id, tile.x, tile.y);
        }
        renderTilePanel(tile);
        return;
      }
      walkTo(unit.id, tile.x, tile.y);
      renderTilePanel(tile);
      return;
    }
  }

  renderTilePanel(tile);
  draw();
}

function walkTo(unitId, x, y) {
  let movedAny = false;
  for (let step = 0; step < 12; step++) {
    const before = unitById(unitId);
    if (!before || (before.x === x && before.y === y) || before.movesLeft <= 0) break;
    if (!call(api.moveUnit, unitId, x, y)) break;
    movedAny = true;
    const next = json(api.state);
    if (!next) break;
    state = next;
    rebuildLookups();
    const after = unitById(unitId);
    if (after) centreOnAfterMove(after);
    if (!after || after.movesLeft <= 0) break;
  }
  if (!movedAny) {
    setHint("That tile cannot be reached right now.");
  }
  refresh(() => {
    const unit = unitById(unitId);
    if (unit) selectUnit(unit.id);
  });
}

function centreOnAfterMove(unit) {
  const { cx, cy } = tileCenter(unit.x, unit.y);
  const sx = cx + camera.x;
  const sy = cy + camera.y;
  const pad = 90;
  if (sx < pad) camera.x += pad - sx;
  if (sx > canvas.clientWidth - pad) camera.x -= sx - (canvas.clientWidth - pad);
  if (sy < pad) camera.y += pad - sy;
  if (sy > canvas.clientHeight - pad) camera.y -= sy - (canvas.clientHeight - pad);
}

function selectUnit(id) {
  selectedUnitId = id;
  activeSubbar = null;
  hideBattlePreview();
  refreshOverlays();
  renderUnitBar();
  draw();
}

// ------------------------------------------------------------ battle card --

function showBattlePreview(preview, isCityBombard = false) {
  const box = document.getElementById("battle-preview");
  if (!preview) { box.classList.add("hidden"); return; }

  const fmtMods = (mods) => {
    const entries = Object.entries(mods || {});
    if (!entries.length) return `<div class="muted">No modifiers</div>`;
    return entries.map(([label, val]) => {
      const pct = Math.round(val * 100);
      return `<div class="${pct >= 0 ? "pos" : "neg"}">${pct >= 0 ? "+" : ""}${pct}% ${escapeHtml(label)}</div>`;
    }).join("");
  };

  box.innerHTML = `
    <div class="bp-title">${isCityBombard ? "City Bombardment Preview" : "Battle Odds Preview"}</div>
    <div class="bp-grid">
      <div class="bp-side">
        <h4>${escapeHtml(preview.attackerName)}</h4>
        <div class="bp-stat">Strength: <b>${preview.attackerStrength}</b></div>
        <div class="bp-stat">HP: ${preview.attackerHealth} &rarr;
          <span class="bp-hp ${preview.attackerHealthAfter <= 0 ? "dead" : ""}">${preview.attackerHealthAfter}</span>
          ${preview.damageToAttacker > 0 ? `(-${preview.damageToAttacker})` : "(no damage)"}
        </div>
        <div class="bp-mods">${fmtMods(preview.attackerModifiers)}</div>
      </div>
      <div class="bp-side">
        <h4>${escapeHtml(preview.defenderName)}</h4>
        <div class="bp-stat">Strength: <b>${preview.defenderStrength}</b></div>
        <div class="bp-stat">HP: ${preview.defenderHealth} &rarr;
          <span class="bp-hp ${preview.defenderHealthAfter <= 0 ? "dead" : ""}">${preview.defenderHealthAfter}</span>
          (-${preview.damageToDefender})
        </div>
        <div class="bp-mods">${fmtMods(preview.defenderModifiers)}</div>
      </div>
    </div>`;
  box.classList.remove("hidden");
}

function hideBattlePreview() {
  document.getElementById("battle-preview").classList.add("hidden");
}

// --------------------------------------------------------------- panels ----

function setHint(text) {
  document.getElementById("hint").textContent = text;
}

function showTab(name) {
  document.querySelectorAll("#tabs button").forEach((tab) => {
    tab.classList.toggle("active", tab.dataset.tab === name);
  });
  document.querySelectorAll(".panel").forEach((panel) => {
    panel.classList.toggle("active", panel.dataset.panel === name);
  });
  draw();
}

function renderPanels() {
  renderTopBar();
  renderUnitBar();
  renderTilePanel(selectedTileCoords ? tileAt(selectedTileCoords.x, selectedTileCoords.y) : null);
  renderCities();
  renderTechs();
  renderPolicies();
  renderDiplomacy();
  renderLog();
}

function renderTopBar() {
  if (!state) return;
  const stats = state.stats || {};
  document.getElementById("civ-dot").style.background = state.color || "#3b82f6";
  document.getElementById("civ-label").textContent = state.civName || "C++ port";

  const yearStr = state.year < 0 ? `${-state.year} BC` : `${state.year} AD`;
  document.getElementById("stat-turn").textContent = `Turn ${state.turn} · ${yearStr}`;

  const goldDelta = Math.round(stats.gold || 0);
  document.getElementById("stat-gold").textContent =
    `\u25CF ${Math.round(state.gold || 0)} (${goldDelta >= 0 ? "+" : ""}${goldDelta})`;

  document.getElementById("stat-science").textContent = `\u25B2 +${round1(stats.science || 0)}`;
  document.getElementById("stat-culture").textContent =
    `\u266A ${Math.floor(state.culture || 0)}/${state.cultureNeededForNextPolicy || 0} (+${round1(stats.culture || 0)})`;

  const happyBtn = document.getElementById("stat-happiness");
  const hVal = state.happiness || 0;
  happyBtn.textContent = `\u263A ${hVal}`;
  happyBtn.classList.toggle("bad", hVal < 0);

  const gaEl = document.getElementById("stat-golden-age");
  const gaTurns = (state.goldenAge && state.goldenAge.turnsLeft) || 0;
  if (gaTurns > 0) {
    gaEl.textContent = `\u2600 GA ${gaTurns}t`;
    gaEl.classList.remove("hidden");
  } else {
    gaEl.classList.add("hidden");
  }

  // Strategic resources summary.
  const strat = (state.resources || []).filter((r) => r.class === "Strategic");
  document.getElementById("stat-resources").textContent =
    strat.map((r) => `${r.name}: ${r.amount}`).join(" · ");

  // Research button.
  const tech = state.tech || {};
  const techBtn = document.getElementById("stat-tech");
  if (tech.freeTechs > 0) {
    techBtn.textContent = `Free Tech (${tech.freeTechs})!`;
    techBtn.classList.add("alert");
  } else if (tech.current) {
    techBtn.textContent = `${tech.current} (${tech.turns}t)`;
    techBtn.classList.remove("alert");
  } else {
    techBtn.textContent = "Choose Research";
    techBtn.classList.add("alert");
  }

  // Alert dots on tabs.
  const techTab = document.querySelector('#tabs button[data-tab="tech"]');
  const polTab = document.querySelector('#tabs button[data-tab="policies"]');
  const cityTab = document.querySelector('#tabs button[data-tab="city"]');
  techTab.classList.toggle("has-alert", (tech.freeTechs > 0) || (!tech.current && (state.cities || []).length > 0));
  polTab.classList.toggle("has-alert", !!(state.canAdoptPolicy || state.greatPersonCanBePicked));
  cityTab.classList.toggle("has-alert", (state.cities || []).some((c) => c.canBombard));

  // Smart Next Turn button text.
  const nextBtn = document.getElementById("btn-next");
  if (tech.freeTechs > 0) nextBtn.textContent = "Pick Free Tech \u203A";
  else if (state.greatPersonCanBePicked) nextBtn.textContent = "Pick Great Person \u203A";
  else if (state.canAdoptPolicy) nextBtn.textContent = "Adopt Policy \u203A";
  else if (!tech.current && (state.cities || []).length > 0) nextBtn.textContent = "Choose Tech \u203A";
  else nextBtn.textContent = "Next Turn \u203A";
}

function round1(value) {
  return Math.round(value * 10) / 10;
}

function renderUnitBar() {
  const bar = document.getElementById("unitbar");
  const subbar = document.getElementById("subbar");
  bar.innerHTML = "";
  const unit = selectedUnitId != null ? unitById(selectedUnitId) : null;
  if (!unit || !unit.mine) {
    subbar.classList.add("hidden");
    activeSubbar = null;
    return;
  }

  const who = document.createElement("div");
  who.className = "who";
  const strInfo = unit.civilian ? "" : (unit.rangedStrength > 0 ? ` · ${unit.strength}/${unit.rangedStrength} str` : ` · ${unit.strength} str`);
  const xpInfo = unit.civilian ? "" : ` · XP ${unit.experience}/${unit.xpForNextLevel} (Lv${unit.level})`;
  const promoTags = (unit.promotions || []).length
    ? `<span class="promo-tags">[${unit.promotions.map(escapeHtml).join(", ")}]</span>`
    : "";
  who.innerHTML = `<b>${escapeHtml(unit.name)}</b><span>${round1(unit.movesLeft)}/${unit.maxMoves} mov · ${unit.health} hp${strInfo}${xpInfo}</span>${promoTags}`;
  bar.appendChild(who);

  // Promote button if XP ready.
  if (unit.canPromote) {
    const promoBtn = document.createElement("button");
    promoBtn.className = "gold-btn";
    promoBtn.textContent = "\u2605 Promote";
    promoBtn.onclick = () => {
      activeSubbar = activeSubbar === "promotions" ? null : "promotions";
      renderSubbar(unit);
    };
    bar.appendChild(promoBtn);
  }

  for (const action of unit.actions || []) {
    if (action.name === "Move unit" || action.name === "Stop movement") continue;
    const button = document.createElement("button");
    button.textContent = action.name;
    button.disabled = !action.enabled;
    if (action.name === "Disband") button.className = "danger";

    if (action.name === "Construct improvement") {
      button.onclick = () => {
        activeSubbar = activeSubbar === "improvements" ? null : "improvements";
        renderSubbar(unit);
      };
    } else {
      button.onclick = () => {
        if (action.name === "Disband" && !confirm(`Disband ${unit.name}?`)) return;
        call(api.doAction, unit.id, action.name);
        activeSubbar = null;
        refresh(() => {
          const still = unitById(unit.id);
          selectedUnitId = still ? unit.id : null;
          refreshOverlays();
          renderUnitBar();
          draw();
        });
      };
    }
    bar.appendChild(button);
  }

  const skip = document.createElement("button");
  skip.textContent = "Next Unit (N)";
  skip.onclick = selectNextIdleUnit;
  bar.appendChild(skip);

  renderSubbar(unit);
}

function renderSubbar(unit) {
  const subbar = document.getElementById("subbar");
  if (!activeSubbar || !unit) {
    subbar.classList.add("hidden");
    return;
  }
  subbar.innerHTML = "";
  const title = document.createElement("div");
  title.className = "subbar-title";
  title.innerHTML = `<span>${activeSubbar === "promotions" ? "Choose a Promotion" : "Choose Tile Improvement"}</span>
    <button style="padding:1px 6px" id="close-subbar">&times;</button>`;
  subbar.appendChild(title);
  title.querySelector("#close-subbar").onclick = () => {
    activeSubbar = null;
    subbar.classList.add("hidden");
  };

  if (activeSubbar === "promotions") {
    const promos = json(api.unitPromotions, unit.id) || [];
    if (!promos.length) {
      subbar.innerHTML += `<span class="muted small">No promotions available.</span>`;
    }
    for (const p of promos) {
      const btn = document.createElement("button");
      btn.innerHTML = `<b>${escapeHtml(p.name)}</b><br><span class="muted small">${escapeHtml(p.effect)}</span>`;
      btn.onclick = () => {
        call(api.promoteUnit, unit.id, p.name);
        activeSubbar = null;
        setHint(`${unit.name} earned ${p.name}!`);
        refresh();
      };
      subbar.appendChild(btn);
    }
  } else if (activeSubbar === "improvements") {
    const imps = json(api.workerImprovements, unit.id) || [];
    if (!imps.length) {
      subbar.innerHTML += `<span class="muted small">No improvements can be built on this tile yet.</span>`;
    }
    for (const imp of imps) {
      const btn = document.createElement("button");
      btn.innerHTML = `<b>${escapeHtml(imp.name)}</b> (${imp.turns}t)${imp.yields ? `<br><span class="muted small">${escapeHtml(imp.yields)}</span>` : ""}`;
      btn.onclick = () => {
        call(api.buildImprovement, unit.id, imp.type);
        activeSubbar = null;
        setHint(`Worker started ${imp.name} (${imp.turns} turns).`);
        refresh();
      };
      subbar.appendChild(btn);
    }
  }
  subbar.classList.remove("hidden");
}

function renderTilePanel(tile) {
  const box = document.getElementById("tile-info");
  if (!tile || tile.unknown) {
    box.innerHTML = `<h3>Tile</h3><p class="muted">Click any explored hex on the map to inspect terrain, yields, and units.</p>`;
    return;
  }
  const y = tile.yields || {};
  const yieldStr = [
    y.food ? `${y.food} Food` : "",
    y.production ? `${y.production} Prod` : "",
    y.gold ? `${y.gold} Gold` : "",
    y.science ? `${y.science} Sci` : "",
    y.culture ? `${y.culture} Cult` : "",
  ].filter(Boolean).join(", ") || "None";

  const rows = [
    ["Coordinates", `${tile.x}, ${tile.y}`],
    ["Terrain", tile.terrain || "—"],
    ["Yields", yieldStr],
  ];
  if (tile.feature) rows.push(["Feature", tile.feature]);
  if (tile.resource) rows.push(["Resource", `${tile.resource} (${tile.resourceClass || ""})`]);
  if (tile.improvement) rows.push(["Improvement", tile.improvement]);
  if (tile.improvementInProgress)
    rows.push(["In Progress", `${tile.improvementInProgress} (${tile.turnsToImprovement}t)`]);
  if (tile.hasRailroad) rows.push(["Route", "Railroad"]);
  else if (tile.hasRoad) rows.push(["Route", "Road"]);
  if (tile.city) rows.push(["City", tile.city]);
  rows.push(["Owner", tile.owner || "Unclaimed"]);
  if (tile.worked) rows.push(["Worked By", tile.workingCity || "Yes"]);
  if (!tile.visible) rows.push(["Visibility", "Explored (in fog)"]);

  let html = `<h3>Tile</h3><table class="kv">`;
  for (const [label, value] of rows)
    html += `<tr><td class="muted">${label}</td><td>${escapeHtml(value)}</td></tr>`;
  html += `</table>`;

  const standing = (state.units || []).filter((u) => u.x === tile.x && u.y === tile.y);
  if (standing.length) {
    html += `<h3>Units Here</h3><div class="list">`;
    for (const u of standing) {
      html += `<button class="item" data-unit="${u.id}">
        <span class="name">${escapeHtml(u.name)} <span class="small muted">(${escapeHtml(u.ownerCiv)})</span></span>
        <span class="cost">${u.health} hp · ${round1(u.movesLeft)}/${u.maxMoves} mov</span>
      </button>`;
    }
    html += `</div>`;
  }

  const rCity = rivalCityAt(tile.x, tile.y);
  if (rCity) {
    html += `<h3>Foreign City</h3><div class="card">
      <div class="card-head"><b>${escapeHtml(rCity.name)}</b><span class="badge ${rCity.atWar ? "war" : "peace"}">${rCity.atWar ? "At War" : "Peace"}</span></div>
      <div class="small muted">Owner: ${escapeHtml(rCity.owner)} · Pop ${rCity.population} · Str ${rCity.strength} · HP ${rCity.health}/${rCity.maxHealth}</div>
    </div>`;
  }

  box.innerHTML = html;
  box.querySelectorAll("[data-unit]").forEach((el) => {
    el.onclick = () => selectUnit(Number(el.dataset.unit));
  });
}

function renderCities() {
  const box = document.getElementById("city-info");
  const cities = state.cities || [];
  if (!cities.length) {
    box.innerHTML = `<h3>Cities</h3><p class="muted">No cities yet &mdash; select your Settler and click <b>Found City</b>.</p>`;
    return;
  }
  selectedCityIndex = Math.min(selectedCityIndex, cities.length - 1);
  const city = cities[selectedCityIndex];

  let html = `<h3>Your Cities</h3><div class="citiestrip">`;
  cities.forEach((other, idx) => {
    html += `<button data-city="${idx}" class="${idx === selectedCityIndex ? "current" : ""}">${other.capital ? "\u2605 " : ""}${escapeHtml(other.name)} (${other.population})${other.canBombard ? " !" : ""}</button>`;
  });
  html += `</div>`;

  // Action buttons for city defense, tile purchase, citizen assignment, razing.
  html += `<div class="btn-row">
    <button id="btn-city-focus">Center</button>
    ${city.canBombard ? `<button id="btn-city-bombard" class="${cityBombardMode ? "active-toggle" : "danger"}">\u2316 Bombard</button>` : ""}
    <button id="btn-city-buytile" class="${cityBuyMode ? "active-toggle" : ""}">Buy Tile</button>
    <button id="btn-city-citizens" class="${cityCitizenMode ? "active-toggle" : ""}">Citizens (${city.freePop} free)</button>
    ${!city.capital ? `<button id="btn-city-raze" class="${city.razing ? "danger" : ""}">${city.razing ? "Stop Razing" : "Raze City"}</button>` : ""}
  </div>`;

  const stats = city.stats || {};
  const foodPct = Math.max(0, Math.min(100, (city.foodStored / Math.max(1, city.foodToGrow)) * 100));
  const prodPct = city.workCost > 0 ? Math.max(0, Math.min(100, (city.workDone / city.workCost) * 100)) : 0;
  const cultPct = Math.max(0, Math.min(100, (city.cultureStored / Math.max(1, city.cultureToTile)) * 100));

  html += `<table class="kv">
    <tr><td class="muted">City</td><td>${escapeHtml(city.name)}${city.capital ? " (Capital)" : ""}${city.razing ? " <span class='warn'>[RAZING]</span>" : ""}</td></tr>
    <tr><td class="muted">Defense</td><td>\u26E8 ${city.strength} (Ranged ${city.rangedStrength}) · HP ${city.health}/${city.maxHealth}</td></tr>
    <tr><td class="muted">Yields</td><td><span style="color:var(--food)">${round1(stats.food)}F</span> · <span style="color:var(--prod)">${round1(stats.production)}P</span> · <span style="color:var(--gold)">${round1(stats.gold)}G</span> · <span style="color:var(--science)">${round1(stats.science)}S</span> · <span style="color:var(--culture)">${round1(stats.culture)}C</span></td></tr>
  </table>
  <div class="small muted" style="margin-top:6px">Growth: Pop ${city.population} (${Math.round(city.foodStored)}/${city.foodToGrow})
    <div class="bar-wrap"><div class="bar-fill food" style="width:${foodPct}%"></div></div>
  </div>
  <div class="small muted" style="margin-top:5px">Producing: <b style="color:#fff">${escapeHtml(city.current || "Nothing")}</b> ${city.turnsToBuild > 0 ? `(${city.turnsToBuild}t)` : ""}
    ${city.workCost > 0 ? `<div class="bar-wrap"><div class="bar-fill prod" style="width:${prodPct}%"></div></div>` : ""}
  </div>
  <div class="small muted" style="margin-top:5px">Border Growth: ${Math.round(city.cultureStored)}/${city.cultureToTile}
    <div class="bar-wrap"><div class="bar-fill culture" style="width:${cultPct}%"></div></div>
  </div>`;

  // Specialist slots if any specialist buildings exist.
  const specB = city.specialistBuildings || [];
  if (specB.length) {
    html += `<h3>Specialists</h3>`;
    for (const s of specB) {
      html += `<div class="spec-row">
        <span>${escapeHtml(s.buildingName)} <span class="muted">(${s.stat})</span></span>
        <span class="spec-controls">
          <button data-spec="${escapeHtml(s.buildingType)}|${s.stat}|-1" ${s.assigned <= 0 ? "disabled" : ""}>-</button>
          <b>${s.assigned}/${s.max}</b>
          <button data-spec="${escapeHtml(s.buildingType)}|${s.stat}|1" ${s.assigned >= s.max ? "disabled" : ""}>+</button>
        </span>
      </div>`;
    }
  }

  // Production queue grouped cleanly.
  const list = json(api.constructions, city.index) || [];
  const groups = [
    ["Units", list.filter((i) => i.category === "unit")],
    ["Buildings", list.filter((i) => i.category === "building")],
    ["Wonders", list.filter((i) => i.category === "wonder")],
    ["Convert Production", list.filter((i) => i.category === "special")],
  ];
  for (const [title, items] of groups) {
    if (!items.length) continue;
    html += `<h3>${title}</h3><div class="list">`;
    for (const item of items) {
      const current = item.type === city.currentType || item.name === city.current;
      const affordable = item.gold > 0 && (state.gold || 0) >= item.gold;
      html += `<div class="prod-row">
        <button class="item ${current ? "current" : ""}" data-build="${escapeHtml(item.type || item.name)}" ${current ? "disabled" : ""}>
          <span><span class="name">${escapeHtml(item.name)}${item.wonder ? " \u2605" : ""}</span>
          ${item.summary ? `<span class="sub">${escapeHtml(item.summary)}</span>` : ""}</span>
          <span class="cost">${item.turns > 0 ? `${item.turns}t · ${item.cost}p` : ""}</span>
        </button>
        ${item.gold > 0 ? `<button class="buy-btn" data-buy="${escapeHtml(item.type || item.name)}" ${affordable ? "" : "disabled"} title="Buy outright">${Math.round(item.gold)}g</button>` : ""}
      </div>`;
    }
    html += `</div>`;
  }

  if ((city.buildings || []).length) {
    html += `<h3>Built Here</h3><div class="small muted">${city.buildings.map(escapeHtml).join(", ")}</div>`;
  }

  const happy = city.happinessList || {};
  const reasons = Object.keys(happy);
  if (reasons.length) {
    html += `<h3>City Happiness (${city.happiness})</h3><div class="small">`;
    for (const reason of reasons) {
      const amt = Number(happy[reason]);
      html += `<div class="note"><span class="${amt < 0 ? "warn" : "ok"}">${amt >= 0 ? "+" : ""}${round1(amt)}</span> ${escapeHtml(reason)}</div>`;
    }
    html += `</div>`;
  }

  box.innerHTML = html;

  box.querySelectorAll("[data-city]").forEach((el) => {
    el.onclick = () => {
      selectedCityIndex = Number(el.dataset.city);
      cityBuyMode = false;
      cityCitizenMode = false;
      cityBombardMode = false;
      refreshOverlays();
      renderCities();
      draw();
    };
  });
  const focusBtn = box.querySelector("#btn-city-focus");
  if (focusBtn) focusBtn.onclick = () => { centreOn(city.x, city.y); draw(); drawMinimap(); };

  const bombardBtn = box.querySelector("#btn-city-bombard");
  if (bombardBtn) bombardBtn.onclick = () => {
    cityBombardMode = !cityBombardMode;
    cityBuyMode = false;
    cityCitizenMode = false;
    refreshOverlays();
    if (cityBombardMode) setHint("Click a red-highlighted enemy unit within 2 tiles to bombard.");
    renderCities();
    draw();
  };

  const buyBtn = box.querySelector("#btn-city-buytile");
  if (buyBtn) buyBtn.onclick = () => {
    cityBuyMode = !cityBuyMode;
    cityCitizenMode = false;
    cityBombardMode = false;
    if (cityBuyMode) {
      centreOn(city.x, city.y);
      setHint("Click any highlighted golden hex around the city to buy it.");
    }
    renderCities();
    draw();
    drawMinimap();
  };

  const citBtn = box.querySelector("#btn-city-citizens");
  if (citBtn) citBtn.onclick = () => {
    cityCitizenMode = !cityCitizenMode;
    cityBuyMode = false;
    cityBombardMode = false;
    if (cityCitizenMode) {
      centreOn(city.x, city.y);
      setHint("Click any owned hex in range to toggle citizen assignment.");
    }
    renderCities();
    draw();
    drawMinimap();
  };

  const razeBtn = box.querySelector("#btn-city-raze");
  if (razeBtn) razeBtn.onclick = () => {
    call(api.toggleRaze, city.index);
    refresh();
  };

  box.querySelectorAll("[data-spec]").forEach((el) => {
    el.onclick = () => {
      const [bName, stat, deltaStr] = el.dataset.spec.split("|");
      call(api.assignSpecialist, city.index, bName, stat, Number(deltaStr));
      refresh();
    };
  });

  box.querySelectorAll("[data-build]").forEach((el) => {
    el.onclick = () => {
      call(api.setProduction, city.index, el.dataset.build);
      refresh();
    };
  });

  box.querySelectorAll("[data-buy]").forEach((el) => {
    el.onclick = () => {
      call(api.buy, city.index, el.dataset.buy);
      refresh();
    };
  });
}

function renderTechs() {
  const box = document.getElementById("tech-info");
  const techs = json(api.techs) || [];
  const techState = state.tech || {};
  const researchingType = techState.currentType;
  const freeTechs = techState.freeTechs || 0;

  let html = "";
  if (freeTechs > 0) {
    html += `<div class="alert-banner"><b>${freeTechs} Free Technolog${freeTechs > 1 ? "ies" : "y"}!</b> Click any available tech below to discover it immediately.</div>`;
  }

  const byEra = new Map();
  for (const t of techs) {
    if (!byEra.has(t.era)) byEra.set(t.era, []);
    byEra.get(t.era).push(t);
  }

  const eras = [...byEra.keys()].sort((a, b) => a - b);
  for (const era of eras) {
    const items = byEra.get(era).sort((a, b) => a.cost - b.cost || a.name.localeCompare(b.name));
    const pending = items.filter((t) => !t.researched);
    if (!pending.length) continue;
    html += `<h3>${ERA_NAMES[era] || `Era ${era}`}</h3><div class="list">`;
    for (const tech of pending) {
      const current = tech.type === researchingType;
      const unlocks = (tech.unlocks || []).slice(0, 4).join(", ");
      const reqs = (tech.requires || []).length ? `Req: ${tech.requires.join(", ")}` : "";
      const subParts = [unlocks ? `Unlocks: ${unlocks}` : "", !tech.canResearch && reqs ? reqs : ""].filter(Boolean);
      html += `<button class="item ${current ? "current" : ""}" data-tech="${escapeHtml(tech.type)}" ${tech.canResearch && (!current || freeTechs > 0) ? "" : "disabled"}>
        <span><span class="name">${escapeHtml(tech.name)}</span>
        ${subParts.length ? `<span class="sub">${escapeHtml(subParts.join(" · "))}</span>` : ""}</span>
        <span class="cost">${freeTechs > 0 && tech.canResearch ? "<span class='badge free'>FREE</span>" : `${tech.turns}t · ${tech.researchLeft}/${tech.cost}`}</span>
      </button>`;
    }
    html += `</div>`;
  }

  const done = techs.filter((t) => t.researched).sort((a, b) => a.era - b.era || a.name.localeCompare(b.name));
  if (done.length) {
    html += `<h3>Researched (${done.length}/${techs.length})</h3><div class="small muted">${done.map((t) => escapeHtml(t.name)).join(", ")}</div>`;
  }

  box.innerHTML = html;
  box.querySelectorAll("[data-tech]").forEach((el) => {
    el.onclick = () => {
      call(api.chooseTech, el.dataset.tech);
      refresh();
    };
  });
}

function renderPolicies() {
  const box = document.getElementById("policy-info");
  const branches = json(api.policies) || [];
  let html = "";

  if (state.greatPersonCanBePicked) {
    html += `<div class="alert-banner"><b>Liberty Complete!</b> Choose a free Great Person near your capital:
      <div class="btn-row" style="margin-bottom:0">
        <button class="gold-btn" data-gp="Great Scientist">Great Scientist</button>
        <button class="gold-btn" data-gp="Great Engineer">Great Engineer</button>
        <button class="gold-btn" data-gp="Great Artist">Great Artist</button>
        <button class="gold-btn" data-gp="Great Merchant">Great Merchant</button>
      </div>
    </div>`;
  }

  html += `<h3>Social Policies</h3>`;
  if (state.canAdoptPolicy) {
    html += `<div class="alert-banner">${state.freePolicies > 0 ? `<b>${state.freePolicies} Free Policy!</b> ` : ""}A new social policy can be adopted now.</div>`;
  } else {
    html += `<p class="small muted">Culture: ${Math.floor(state.culture || 0)} / ${state.cultureNeededForNextPolicy} (+${round1((state.stats && state.stats.culture) || 0)}/turn).</p>`;
  }

  branches.sort((a, b) => a.name.localeCompare(b.name));
  for (const branch of branches) {
    html += `<div class="branch">
      <div class="branch-head">
        <h4>${escapeHtml(branch.name)}${branch.adopted ? '<span class="taken">\u2713 Opened</span>' : ""}</h4>
        ${!branch.adopted ? `<button class="small ${branch.canAdopt ? "gold-btn" : ""}" data-policy="${escapeHtml(branch.name)}" ${branch.canAdopt ? "" : "disabled"}>Adopt ${escapeHtml(branch.name)}</button>` : ""}
      </div>
      ${branch.description ? `<div class="small muted" style="margin-bottom:6px">${escapeHtml(branch.description)}</div>` : ""}
      <div class="list">`;
    for (const policy of branch.policies || []) {
      const reqLabel = policy.adopted ? "\u2713"
                     : policy.isComplete ? "Branch finisher"
                     : (policy.requires || []).join(", ");
      html += `<button class="item ${policy.adopted ? "current" : ""}" data-policy="${escapeHtml(policy.name)}" ${policy.canAdopt ? "" : "disabled"}>
        <span><span class="name">${escapeHtml(policy.name)}</span>
        ${policy.description ? `<span class="sub">${escapeHtml(policy.description)}</span>` : ""}</span>
        <span class="cost">${escapeHtml(reqLabel)}</span>
      </button>`;
    }
    html += `</div></div>`;
  }

  box.innerHTML = html;
  box.querySelectorAll("[data-policy]").forEach((el) => {
    el.onclick = () => {
      call(api.adoptPolicy, el.dataset.policy);
      refresh();
    };
  });
  box.querySelectorAll("[data-gp]").forEach((el) => {
    el.onclick = () => {
      call(api.pickGreatPerson, el.dataset.gp);
      setHint(`A ${el.dataset.gp} has joined us near the capital!`);
      refresh();
    };
  });
}

function renderDiplomacy() {
  const box = document.getElementById("diplomacy-info");
  const diplo = json(api.diplomacy) || { rivals: [], myResources: [], activeDeals: [] };

  // Scoreboard across all civilizations.
  const civs = [...(state.civilizations || [])].sort((a, b) => b.score - a.score);
  let html = `<h3>World Scoreboard</h3><table class="kv">`;
  for (const c of civs) {
    const status = c.defeated ? "Defeated" : (c.isPlayer ? "You" : (c.atWar ? "War" : (c.met ? "Peace" : "Unmet")));
    html += `<tr>
      <td><span class="civ-dot" style="background:${c.color};margin-right:6px"></span>${escapeHtml(c.civName)}</td>
      <td class="small muted">${c.citiesCount} cities · Mil ${c.militaryStrength} · <b>${c.score}</b> (${status})</td>
    </tr>`;
  }
  html += `</table>`;

  const rivals = diplo.rivals || [];
  html += `<h3>Met Civilizations (${rivals.length})</h3>`;
  if (!rivals.length) {
    html += `<p class="muted small">Explore the map with your Scout and Warriors to meet rival civilizations.</p>`;
  }

  const myRes = diplo.myResources || [];
  for (const r of rivals) {
    const stateBadge = r.defeated ? `<span class="badge">Defeated</span>`
                     : r.atWar ? `<span class="badge war">AT WAR</span>`
                     : r.friends ? `<span class="badge friend">Friends</span>`
                     : `<span class="badge peace">Peace</span>`;
    const extras = [
      r.peaceTreatyTurns > 0 ? `Peace treaty (${r.peaceTreatyTurns}t)` : "",
      r.openBordersThemToUs ? "Open Borders" : "",
      r.denouncedByUs ? "Denounced" : "",
    ].filter(Boolean).join(" · ");

    const factorsText = (r.opinionFactors || [])
      .map((f) => `<span class="${f.value >= 0 ? "ok" : "warn"}">${f.value >= 0 ? "+" : ""}${f.value} ${escapeHtml(f.label)}</span>`)
      .join(" · ");

    html += `<div class="card" data-rival="${escapeHtml(r.civName)}">
      <div class="card-head">
        <span><span class="civ-dot" style="background:${r.color};margin-right:6px"></span><b>${escapeHtml(r.civName)}</b> <span class="small muted">${escapeHtml(r.leaderName)}</span></span>
        ${stateBadge}
      </div>
      <div class="small muted">Attitude: <b style="color:#fff">${escapeHtml(r.attitude)}</b> (${r.opinion >= 0 ? "+" : ""}${r.opinion}) · Gold ${r.gold} · Cities ${r.citiesCount} · Mil ${r.militaryStrength}</div>
      ${extras ? `<div class="small muted">${escapeHtml(extras)}</div>` : ""}
      ${factorsText ? `<div class="small" style="margin-top:3px">${factorsText}</div>` : ""}`;

    if (!r.defeated) {
      html += `<div class="btn-row">`;
      if (r.atWar) {
        const pe = r.peaceEval || {};
        const label = pe.willAccept
          ? (pe.goldFromPlayer > 0 ? `Peace (Pay ${pe.goldFromPlayer}g)` : pe.goldFromPlayer < 0 ? `Peace (+${-pe.goldFromPlayer}g)` : "Sign Peace")
          : "Propose Peace";
        html += `<button class="primary" data-diplo="make_peace" data-target="${escapeHtml(r.civName)}">${label}</button>`;
      } else {
        html += `<button class="danger" data-diplo="declare_war" data-target="${escapeHtml(r.civName)}" ${r.canDeclareWar ? "" : "disabled"}>Declare War</button>`;
        if (!r.openBordersThemToUs) {
          html += `<button data-diplo="open_borders" data-target="${escapeHtml(r.civName)}">Open Borders</button>`;
        }
        if (!r.friends) {
          html += `<button data-diplo="friendship" data-target="${escapeHtml(r.civName)}">Friendship</button>`;
        }
        if (!r.denouncedByUs) {
          html += `<button data-diplo="denounce" data-target="${escapeHtml(r.civName)}">Denounce</button>`;
        }
      }
      html += `</div>`;

      if (r.atWar && r.peaceEval && r.peaceEval.reason) {
        html += `<div class="small muted">${escapeHtml(r.peaceEval.reason)}</div>`;
      }

      // Resource trading panel when at peace.
      if (!r.atWar && (myRes.length || (r.resources || []).length)) {
        const offerOpts = [`<option value="">Offer: None</option>`]
          .concat(myRes.map((x) => `<option value="${escapeHtml(x.type)}">Offer: ${escapeHtml(x.name)} (${x.amount})</option>`)).join("");
        const reqOpts = [`<option value="">Request: None</option>`]
          .concat((r.resources || []).map((x) => `<option value="${escapeHtml(x.type)}">Want: ${escapeHtml(x.name)} (${x.amount})</option>`)).join("");
        html += `<div class="trade-grid">
          <select class="trade-offer">${offerOpts}</select>
          <select class="trade-req">${reqOpts}</select>
          <input class="trade-gold" type="number" value="0" step="25" placeholder="Gold (+/-)" title="Positive: you pay gold; Negative: you request gold">
          <button data-trade="${escapeHtml(r.civName)}">Propose Trade</button>
        </div>`;
      }
    }
    html += `</div>`;
  }

  if ((diplo.activeDeals || []).length) {
    html += `<h3>Active Deals</h3><div class="small">`;
    for (const d of diplo.activeDeals) {
      html += `<div class="note">${escapeHtml(d.fromCiv)} &rarr; ${escapeHtml(d.toCiv)}: <b>${escapeHtml(d.resource)}</b> (${d.turnsRemaining}t left)</div>`;
    }
    html += `</div>`;
  }

  box.innerHTML = html;

  box.querySelectorAll("[data-diplo]").forEach((el) => {
    el.onclick = () => {
      const action = el.dataset.diplo;
      const target = el.dataset.target;
      if (action === "declare_war" && !confirm(`Declare war on ${target}?`)) return;
      const res = json(api.diplomacyAction, JSON.stringify({ action, target, mutual: true, gold: 0 }));
      if (res && res.message) setHint(res.message);
      refresh();
    };
  });

  box.querySelectorAll("[data-trade]").forEach((el) => {
    el.onclick = () => {
      const card = el.closest(".card");
      const target = el.dataset.trade;
      const offerResource = card.querySelector(".trade-offer").value;
      const requestResource = card.querySelector(".trade-req").value;
      const gold = Number(card.querySelector(".trade-gold").value || 0);
      const res = json(api.diplomacyAction, JSON.stringify({
        action: "trade_resource",
        target,
        offerResource,
        requestResource,
        gold,
      }));
      if (res && res.message) setHint(res.message);
      refresh();
    };
  });
}

function renderLog() {
  const box = document.getElementById("log-info");
  const notes = state.notifications || [];
  if (!notes.length) {
    box.innerHTML = `<h3>Turn Log</h3><p class="muted small">Nothing reported this turn yet.</p>`;
    return;
  }
  let html = `<h3>Turn Log</h3><div>`;
  for (const note of [...notes].reverse()) {
    const clickable = note.x != null;
    const text = note.text || "";
    const cls = /attacked|destroyed|conquered|war|starving|razed/i.test(text) ? "combat"
              : /grown|founded|born|golden age|completed|discovered/i.test(text) ? "good"
              : /met |peace|trade|borders|friendship/i.test(text) ? "diplo" : "";
    html += `<div class="note ${cls} ${clickable ? "clickable" : ""}" ${clickable ? `data-goto="${note.x},${note.y}"` : ""}>${escapeHtml(text)}</div>`;
  }
  html += `</div>`;
  box.innerHTML = html;
  box.querySelectorAll("[data-goto]").forEach((el) => {
    el.onclick = () => {
      const [x, y] = el.dataset.goto.split(",").map(Number);
      centreOn(x, y);
      draw();
      drawMinimap();
    };
  });
}

function renderEmpireModal() {
  const body = document.getElementById("empire-body");
  if (!state) return;
  const happy = state.happinessBreakdown || {};
  const ga = state.goldenAge || {};
  const gp = state.greatPeople || {};
  const gpp = gp.points || {};
  const sv = state.scienceVictory || {};

  let html = `<h3>Empire Happiness (Total: ${state.happiness})</h3><table class="kv">`;
  for (const [k, v] of Object.entries(happy)) {
    const n = Number(v);
    html += `<tr><td class="muted">${escapeHtml(k)}</td><td class="${n < 0 ? "warn" : "ok"}">${n >= 0 ? "+" : ""}${round1(n)}</td></tr>`;
  }
  html += `</table>`;

  html += `<h3>Golden Age</h3><table class="kv">
    <tr><td class="muted">Status</td><td>${ga.turnsLeft > 0 ? `<b class="gold-text">Active (${ga.turnsLeft} turns left)</b>` : `${ga.storedHappiness || 0} / ${ga.required || 500} happiness`}</td></tr>
  </table>`;

  html += `<h3>Great People (Next at ${gp.pointsForNext || 100})</h3><table class="kv">
    <tr><td class="muted">Great Scientist</td><td>${round1(gpp.science || 0)}</td></tr>
    <tr><td class="muted">Great Engineer</td><td>${round1(gpp.production || 0)}</td></tr>
    <tr><td class="muted">Great Merchant</td><td>${round1(gpp.gold || 0)}</td></tr>
    <tr><td class="muted">Great Artist</td><td>${round1(gpp.culture || 0)}</td></tr>
  </table>`;

  html += `<h3>Victory Progress</h3><table class="kv">
    <tr><td class="muted">Spaceship Parts (Science)</td><td>${sv.builtParts || 0} / ${sv.totalParts || 6}</td></tr>
    <tr><td class="muted">Policy Branches Completed (Cultural)</td><td>${(state.policies || []).filter((p) => p.endsWith("Complete")).length} / 4</td></tr>
  </table>`;

  body.innerHTML = html;
}

function checkVictoryBanner() {
  if (!state || !state.victory || !state.victory.type || state.victory.continued) return;
  const key = `${state.victory.type}:${state.victory.winner}:${state.turn}`;
  if (lastVictoryShown === key) return;
  lastVictoryShown = key;

  const isDefeat = state.victory.type === "Defeat";
  const playerWon = state.victory.winner === state.civName;
  document.getElementById("victory-title").textContent =
    isDefeat ? "Defeat" : playerWon ? `${state.victory.type} Victory!` : `${state.victory.winner} Wins (${state.victory.type})`;
  document.getElementById("victory-body").innerHTML = isDefeat
    ? `<p>Your civilization has fallen on Turn ${state.turn}.</p>`
    : playerWon
      ? `<p>Congratulations! <b>${escapeHtml(state.civName)}</b> achieved a <b>${escapeHtml(state.victory.type)} Victory</b> on Turn ${state.turn}!</p>`
      : `<p><b>${escapeHtml(state.victory.winner)}</b> achieved a ${escapeHtml(state.victory.type)} Victory on Turn ${state.turn}.</p>`;
  document.getElementById("btn-continue-game").classList.toggle("hidden", isDefeat);
  document.getElementById("modal-victory").classList.remove("hidden");
}

function selectNextIdleUnit() {
  if (!state) return;
  const idle = (state.units || []).filter(
    (u) => u.mine && u.movesLeft > 0 && u.action !== "sleep" && !u.fortified && u.action !== "automation" && u.action !== "exploration"
  );
  if (!idle.length) {
    setHint("All units have acted this turn. Press Enter for Next Turn.");
    return;
  }
  const curIdx = idle.findIndex((u) => u.id === selectedUnitId);
  const next = idle[(curIdx + 1) % idle.length];
  centreOn(next.x, next.y);
  selectUnit(next.id);
  drawMinimap();
}

function escapeHtml(text) {
  return String(text).replace(/[&<>"']/g, (ch) => ({
    "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;",
  }[ch]));
}

// ------------------------------------------------------------------ ui -----

function wire() {
  document.querySelectorAll("#tabs button").forEach((tab) => {
    tab.onclick = () => showTab(tab.dataset.tab);
  });

  document.querySelectorAll("[data-close]").forEach((btn) => {
    btn.onclick = () => document.getElementById(btn.dataset.close).classList.add("hidden");
  });

  document.getElementById("stat-tech").onclick = () => showTab("tech");
  document.getElementById("stat-happiness").onclick = () => {
    renderEmpireModal();
    document.getElementById("modal-empire").classList.remove("hidden");
  };

  document.getElementById("btn-yields").onclick = () => {
    showYields = !showYields;
    document.getElementById("btn-yields").classList.toggle("active-toggle", showYields);
    draw();
  };

  document.getElementById("btn-next").onclick = () => {
    if (!state) return;
    if ((state.tech && state.tech.freeTechs > 0)) {
      showTab("tech");
      setHint("Choose your free technology first.");
      return;
    }
    if (state.greatPersonCanBePicked) {
      showTab("policies");
      setHint("Choose your free Great Person from Liberty Complete.");
      return;
    }
    if (state.canAdoptPolicy) {
      showTab("policies");
      setHint("Adopt a social policy before ending the turn.");
      return;
    }
    if (state.tech && !state.tech.current && (state.cities || []).length > 0) {
      showTab("tech");
      setHint("Choose a technology to research first.");
      return;
    }
    call(api.nextTurn);
    selectedUnitId = null;
    activeSubbar = null;
    cityBuyMode = false;
    cityCitizenMode = false;
    cityBombardMode = false;
    hideBattlePreview();
    refresh();
  };

  document.getElementById("btn-new").onclick = () => {
    document.getElementById("modal-newgame").classList.remove("hidden");
  };

  document.getElementById("btn-start-game").onclick = () => {
    const civ = document.getElementById("setup-civ").value || "Babylon";
    const diff = document.getElementById("setup-difficulty").value || "Chieftain";
    const rivals = Number(document.getElementById("setup-rivals").value || 3);
    const [w, h] = (document.getElementById("setup-size").value || "40x26").split("x").map(Number);
    const seedVal = Number(document.getElementById("setup-seed").value || 0);
    const seed = seedVal > 0 ? seedVal : Math.floor(Math.random() * 1e9);

    json(api.newGameEx, civ, diff, rivals, w, h, seed);
    selectedUnitId = null;
    selectedCityIndex = 0;
    activeSubbar = null;
    cityBuyMode = false;
    cityCitizenMode = false;
    cityBombardMode = false;
    lastVictoryShown = "";
    document.getElementById("modal-newgame").classList.add("hidden");
    document.getElementById("modal-victory").classList.add("hidden");
    refresh(() => focusStart());
    setHint(`New game started as ${civ} (${diff}, ${rivals} rivals).`);
  };

  document.getElementById("btn-continue-game").onclick = () => {
    call(api.continueGame);
    document.getElementById("modal-victory").classList.add("hidden");
    refresh();
  };
  document.getElementById("btn-victory-new").onclick = () => {
    document.getElementById("modal-victory").classList.add("hidden");
    document.getElementById("modal-newgame").classList.remove("hidden");
  };

  document.getElementById("btn-save").onclick = () => {
    const text = call(api.save);
    if (!text || text === "{}") return;
    localStorage.setItem(SAVE_KEY, text);
    setHint("Game saved in this browser.");
  };

  document.getElementById("btn-load").onclick = () => {
    const saved = localStorage.getItem(SAVE_KEY);
    if (!saved) {
      setHint("No saved game found in this browser yet.");
      return;
    }
    const loaded = json(api.load, saved);
    if (!loaded || loaded.error) {
      setHint("Could not load save: " + ((loaded && loaded.error) || "unknown error"));
      return;
    }
    selectedUnitId = null;
    selectedCityIndex = 0;
    refresh(() => focusStart());
    setHint("Saved game loaded.");
  };

  // Map pan & hover.
  canvas.addEventListener("mousedown", (event) => {
    dragging = true;
    dragged = false;
    dragFrom = { x: event.clientX, y: event.clientY, cameraX: camera.x, cameraY: camera.y };
  });
  window.addEventListener("mousemove", (event) => {
    if (minimapDragging) {
      panFromMinimap(event);
      return;
    }
    if (dragging && dragFrom) {
      const dx = event.clientX - dragFrom.x;
      const dy = event.clientY - dragFrom.y;
      if (Math.abs(dx) > 4 || Math.abs(dy) > 4) {
        dragged = true;
        camera.x = dragFrom.cameraX + dx;
        camera.y = dragFrom.cameraY + dy;
        draw();
        drawMinimap();
      }
      return;
    }
    const rect = canvas.getBoundingClientRect();
    if (event.clientX < rect.left || event.clientX > rect.right ||
        event.clientY < rect.top || event.clientY > rect.bottom) return;
    const tile = pixelToTile(event.clientX - rect.left - camera.x, event.clientY - rect.top - camera.y);
    if (tile && (!hovered || tile.x !== hovered.x || tile.y !== hovered.y)) {
      hovered = tile;
      const k = keyXY(tile.x, tile.y);
      if (cityBombardMode && bombardTargets.has(k)) {
        showBattlePreview(bombardTargets.get(k).preview, true);
      } else if (selectedUnitId != null && attackUnitTargets.has(k)) {
        showBattlePreview(attackUnitTargets.get(k).preview, false);
      } else if (selectedUnitId != null && attackCityTargets.has(k)) {
        showBattlePreview(attackCityTargets.get(k).preview, false);
      } else {
        hideBattlePreview();
      }
      draw();
    }
  });
  window.addEventListener("mouseup", () => {
    dragging = false;
    minimapDragging = false;
  });
  canvas.addEventListener("click", onClick);
  canvas.addEventListener("wheel", (event) => {
    event.preventDefault();
    const before = camera.size;
    camera.size = Math.max(12, Math.min(60, camera.size * (event.deltaY < 0 ? 1.1 : 0.9)));
    const scale = camera.size / before;
    const rect = canvas.getBoundingClientRect();
    const px = event.clientX - rect.left;
    const py = event.clientY - rect.top;
    camera.x = px - (px - camera.x) * scale;
    camera.y = py - (py - camera.y) * scale;
    draw();
    drawMinimap();
  }, { passive: false });

  // Minimap click/drag panning.
  function panFromMinimap(event) {
    if (!state) return;
    const rect = minimap.getBoundingClientRect();
    const fx = Math.max(0, Math.min(1, (event.clientX - rect.left) / rect.width));
    const fy = Math.max(0, Math.min(1, (event.clientY - rect.top) / rect.height));
    centreOn(Math.floor(fx * state.mapWidth), Math.floor(fy * state.mapHeight));
    draw();
    drawMinimap();
  }
  minimap.addEventListener("mousedown", (e) => { minimapDragging = true; panFromMinimap(e); });

  // Keyboard shortcuts.
  window.addEventListener("keydown", (event) => {
    if (event.target.tagName === "INPUT" || event.target.tagName === "SELECT") return;
    if (event.key === "Enter") {
      document.getElementById("btn-next").click();
    } else if (event.key === "Escape") {
      selectedUnitId = null;
      activeSubbar = null;
      cityBuyMode = false;
      cityCitizenMode = false;
      cityBombardMode = false;
      hideBattlePreview();
      refreshOverlays();
      draw();
      renderUnitBar();
    } else if (event.key === "n" || event.key === "N" || event.key === " ") {
      event.preventDefault();
      selectNextIdleUnit();
    } else if (event.key === "y" || event.key === "Y") {
      document.getElementById("btn-yields").click();
    } else if (event.key === "f" || event.key === "F") {
      if (selectedUnitId != null) {
        call(api.doAction, selectedUnitId, "Fortify");
        refresh();
      }
    } else if (event.key === "e" || event.key === "E") {
      if (selectedUnitId != null) {
        call(api.doAction, selectedUnitId, "Explore");
        refresh();
      }
    } else if (event.key === "ArrowLeft" || event.key === "a") {
      camera.x += 60; draw(); drawMinimap();
    } else if (event.key === "ArrowRight" || event.key === "d") {
      camera.x -= 60; draw(); drawMinimap();
    } else if (event.key === "ArrowUp" || event.key === "w") {
      camera.y += 60; draw(); drawMinimap();
    } else if (event.key === "ArrowDown" || event.key === "s") {
      camera.y -= 60; draw(); drawMinimap();
    }
  });

  window.addEventListener("resize", () => { draw(); drawMinimap(); });
}

function focusStart() {
  if (!state) return;
  const cities = state.cities || [];
  const units = (state.units || []).filter((u) => u.mine);
  const target = cities[0] || units[0];
  if (target) {
    centreOn(target.x, target.y);
    draw();
    drawMinimap();
  }
}

// ---------------------------------------------------------------- start ----

async function main() {
  try {
    await boot();
  } catch (err) {
    document.getElementById("loading").textContent = "Failed to load game engine: " + err.message;
    return;
  }

  // Populate New Game setup selects.
  const civSelect = document.getElementById("setup-civ");
  const civs = json(api.civilizations) || [];
  civSelect.innerHTML = "";
  for (const c of civs) {
    const opt = document.createElement("option");
    opt.value = c.name;
    opt.textContent = c.leader ? `${c.name} (${c.leader})` : c.name;
    civSelect.appendChild(opt);
  }
  civSelect.value = "Babylon";

  const diffSelect = document.getElementById("setup-difficulty");
  const diffs = json(api.difficulties) || [];
  diffSelect.innerHTML = "";
  for (const d of diffs) {
    const opt = document.createElement("option");
    opt.value = d.name;
    opt.textContent = d.name;
    diffSelect.appendChild(opt);
  }
  diffSelect.value = "Chieftain";

  wire();
  json(api.newGameEx, "Babylon", "Chieftain", 3, 40, 26, Math.floor(Math.random() * 1e9));
  refresh(() => focusStart());
  document.getElementById("loading").classList.add("hidden");
  setHint("Click a unit to move, attack, or found a city. Press N for next idle unit, Y for yields, Enter for Next Turn.");
}

main();

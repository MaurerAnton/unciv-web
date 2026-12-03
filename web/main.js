// The page that plays the port.
//
// Everything here draws and asks; nothing here knows a rule of the game. Each
// turn the browser asks src/web/WebApi.cpp for the whole state as json and draws
// it, and every click goes back the same way as one of the calls that file
// exports - so whatever the port learns to do shows up here without this file
// having to be told about it.

const SAVE_KEY = "unciv-cpp-save";

const api = {};

let state = null;
let selectedUnitId = null;
let selectedCityIndex = 0;
let hovered = null;
let camera = { x: 0, y: 0, size: 26 };
let dragging = false;
let dragFrom = null;

const canvas = document.getElementById("map");
const ctx = canvas.getContext("2d");

// ---------------------------------------------------------------- wasm -----

async function boot() {
  const module = await UncivModule({ locateFile: (file) => "./" + file });
  const wrap = (name, result, args) => module.cwrap(name, result, args || []);
  api.state = wrap("unciv_state", "string");
  api.newGame = wrap("unciv_new_game", "string", ["number"]);
  api.nextTurn = wrap("unciv_next_turn", null);
  api.city = wrap("unciv_city", "string", ["number"]);
  api.constructions = wrap("unciv_constructions", "string", ["number"]);
  api.setProduction = wrap("unciv_set_production", "number", ["number", "string"]);
  api.buy = wrap("unciv_buy", "number", ["number", "string"]);
  api.moveUnit = wrap("unciv_move_unit", "number", ["number", "number", "number"]);
  api.doAction = wrap("unciv_do_action", "number", ["number", "string"]);
  api.attackTargets = wrap("unciv_attack_targets", "string", ["number"]);
  api.attack = wrap("unciv_attack", "number", ["number", "number"]);
  api.techs = wrap("unciv_techs", "string");
  api.chooseTech = wrap("unciv_choose_tech", "number", ["string"]);
  api.policies = wrap("unciv_policies", "string");
  api.adoptPolicy = wrap("unciv_adopt_policy", "number", ["string"]);
  api.difficulties = wrap("unciv_difficulties", "string");
  api.setDifficulty = wrap("unciv_set_difficulty", "number", ["string"]);
  api.save = wrap("unciv_save", "string");
  api.load = wrap("unciv_load", "string", ["string"]);
  return module;
}

// ---------------------------------------------------------------- state ----

function call(fn, ...args) {
  try {
    return fn(...args);
  } catch (err) {
    setHint("The game could not do that: " + err.message);
    return null;
  }
}

function json(fn, ...args) {
  const text = call(fn, ...args);
  if (!text) return null;
  try {
    return JSON.parse(text);
  } catch (err) {
    return null;
  }
}

function refresh(fn) {
  const next = json(api.state);
  if (next) {
    state = next;
    if (state.difficulty) document.getElementById("difficulty").value = state.difficulty;
  }
  draw();
  renderPanels();
  if (fn) fn();
}

function unitById(id) {
  return (state.units || []).find((unit) => unit.id === id) || null;
}

function tileAt(x, y) {
  return (state.tiles || []).find((tile) => tile.x === x && tile.y === y) || null;
}

function cityAt(x, y) {
  const tile = tileAt(x, y);
  const name = tile && tile.city;
  if (!name) return null;
  return (state.cities || []).find((city) => city.name === name) || null;
}

// ---------------------------------------------------------------- board ----

const TERRAIN_COLOURS = {
  Ocean: "#12395f",
  Coast: "#1d5d92",
  Grassland: "#40762f",
  Plains: "#84762f",
  Desert: "#c9ad63",
  Tundra: "#8e9a7c",
  Snow: "#dfe7ec",
  Hills: "#5c6b34",
  Mountain: "#6d6355",
};

const FEATURE_COLOURS = {
  Forest: "#1f4a22",
  Jungle: "#2a6b31",
  Marsh: "#4a5b3c",
  Ice: "#cfe0ea",
  "Flood plains": "#a89257",
  Oasis: "#4f8f6a",
  Atoll: "#2c7f9c",
  Fallout: "#5b5148",
};

function terrainColour(tile) {
  return TERRAIN_COLOURS[tile.terrain] || "#4a4a4a";
}

// The map is kept on axial coordinates (x across, y down the column), which is
// how the port's own TileMap counts its neighbours, so a tile's six neighbours
// are the six hexes drawn around it.
function tileCenter(x, y) {
  const size = camera.size;
  return {
    cx: size * 1.5 * x + size,
    cy: size * Math.sqrt(3) * (y + x / 2) + (size * Math.sqrt(3)) / 2,
  };
}

function pixelToTile(px, py) {
  const size = camera.size;
  const q = ((2 / 3) * (px - size)) / size;
  const r = (py - (size * Math.sqrt(3)) / 2) / (size * Math.sqrt(3)) - q / 2;
  let best = null;
  let bestDistance = Infinity;
  for (const tile of state.tiles) {
    const { cx, cy } = tileCenter(tile.x, tile.y);
    const distance = (cx - px) * (cx - px) + (cy - py) * (cy - py);
    if (distance < bestDistance) {
      bestDistance = distance;
      best = tile;
    }
  }
  return bestDistance <= size * size ? best : null;
}

function hexPath(cx, cy, size) {
  ctx.beginPath();
  for (let i = 0; i < 6; i++) {
    const angle = (Math.PI / 180) * (60 * i);
    const vx = cx + size * Math.cos(angle);
    const vy = cy + size * Math.sin(angle);
    if (i === 0) ctx.moveTo(vx, vy);
    else ctx.lineTo(vx, vy);
  }
  ctx.closePath();
}

function draw() {
  const dpr = window.devicePixelRatio || 1;
  const width = canvas.clientWidth;
  const height = canvas.clientHeight;
  canvas.width = width * dpr;
  canvas.height = height * dpr;
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.clearRect(0, 0, width, height);
  ctx.save();
  ctx.translate(camera.x, camera.y);

  if (!state) {
    ctx.restore();
    return;
  }

  const size = camera.size;
  const visibleOnly = -size * 4;

  for (const tile of state.tiles) {
    const { cx, cy } = tileCenter(tile.x, tile.y);
    if (cx + camera.x < visibleOnly || cx + camera.x > width - visibleOnly) continue;
    if (cy + camera.y < visibleOnly || cy + camera.y > height - visibleOnly) continue;

    if (tile.unknown) {
      hexPath(cx, cy, size);
      ctx.fillStyle = "#0b0e12";
      ctx.fill();
      continue;
    }

    hexPath(cx, cy, size);
    ctx.fillStyle = terrainColour(tile);
    ctx.fill();
    if (FEATURE_COLOURS[tile.feature]) {
      ctx.save();
      ctx.clip();
      ctx.fillStyle = FEATURE_COLOURS[tile.feature];
      ctx.globalAlpha = 0.55;
      ctx.beginPath();
      ctx.arc(cx, cy, size * 0.72, 0, Math.PI * 2);
      ctx.fill();
      ctx.restore();
    }

    if (tile.improvement) {
      ctx.fillStyle = "rgba(255,255,255,.75)";
      ctx.font = `${Math.round(size * 0.62)}px serif`;
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      ctx.fillText("\u2692", cx, cy - size * 0.05);
    } else if (tile.resource) {
      ctx.fillStyle = "rgba(255,255,255,.8)";
      ctx.beginPath();
      ctx.arc(cx, cy + size * 0.5, size * 0.13, 0, Math.PI * 2);
      ctx.fill();
    }

    if (tile.mine) {
      ctx.strokeStyle = "rgba(150,200,255,.5)";
      ctx.lineWidth = 1.5;
      hexPath(cx, cy, size * 0.94);
      ctx.stroke();
    }

    ctx.strokeStyle = "rgba(0,0,0,.35)";
    ctx.lineWidth = 1;
    hexPath(cx, cy, size);
    ctx.stroke();

    if (!tile.visible) {
      hexPath(cx, cy, size);
      ctx.fillStyle = "rgba(0,0,0,.45)";
      ctx.fill();
    }

    if (hovered && hovered.x === tile.x && hovered.y === tile.y) {
      ctx.strokeStyle = "#fff";
      ctx.lineWidth = 2;
      hexPath(cx, cy, size);
      ctx.stroke();
    }
  }

  // Cities stand out with their name on them.
  for (const city of state.cities || []) {
    const { cx, cy } = tileCenter(city.x, city.y);
    if (cx + camera.x < -50 || cx + camera.x > width + 50) continue;
    if (cy + camera.y < -50 || cy + camera.y > height + 50) continue;
    ctx.fillStyle = "#e9eef4";
    ctx.strokeStyle = "#0b0e12";
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.roundRect
      ? ctx.roundRect(cx - size * 0.75, cy - size * 0.35, size * 1.5, size * 0.7, 4)
      : ctx.rect(cx - size * 0.75, cy - size * 0.35, size * 1.5, size * 0.7);
    ctx.fill();
    ctx.stroke();
    ctx.fillStyle = "#16202b";
    ctx.font = `600 ${Math.max(9, Math.round(size * 0.42))}px sans-serif`;
    ctx.textAlign = "center";
    ctx.textBaseline = "middle";
    ctx.fillText(city.name, cx, cy);
    if (city.population) {
      ctx.fillStyle = "#2f5d3a";
      ctx.fillText(String(city.population), cx + size * 0.62, cy + size * 0.5);
    }
  }

  // Units last, so nothing draws over them.
  for (const unit of state.units || []) {
    const { cx, cy } = tileCenter(unit.x, unit.y);
    const selected = unit.id === selectedUnitId;
    const ours = unit.mine;
    ctx.fillStyle = ours ? "#4d7fd6" : "#c4553f";
    if (!ours) ctx.fillStyle = "#d0704f";
    ctx.strokeStyle = selected ? "#ffe27a" : "#0b0e12";
    ctx.lineWidth = selected ? 3 : 1.5;
    ctx.beginPath();
    ctx.arc(cx, cy, size * 0.5, 0, Math.PI * 2);
    ctx.fill();
    ctx.stroke();

    ctx.fillStyle = "#fff";
    ctx.font = `700 ${Math.max(9, Math.round(size * 0.44))}px sans-serif`;
    ctx.textAlign = "center";
    ctx.textBaseline = "middle";
    ctx.fillText(shortUnitName(unit), cx, cy);

    if (ours && unit.movesLeft > 0) {
      ctx.fillStyle = "#ffe27a";
      ctx.beginPath();
      ctx.arc(cx + size * 0.42, cy + size * 0.42, size * 0.13, 0, Math.PI * 2);
      ctx.fill();
    }
  }

  ctx.restore();
}

// The model answers in Civ5 ids - IMPROVEMENT_ANCIENT_RUINS - which read better
// as words when a player is told what is lying on the ground.
function improvementName(id) {
  if (!id || id === "IMPROVEMENT_NONE") return "";
  const words = id.replace(/^IMPROVEMENT_/, "").toLowerCase().split("_");
  return words.join(" ");
}

function shortUnitName(unit) {
  const name = unit.name || "?";
  const word = name.split(" ")[0];
  return word.slice(0, 3).toUpperCase();
}

function centreOn(x, y) {
  const { cx, cy } = tileCenter(x, y);
  camera.x = canvas.clientWidth / 2 - cx;
  camera.y = canvas.clientHeight / 2 - cy;
}

// ------------------------------------------------------------- clicking ----

function onClick(event) {
  if (!state) return;
  const rect = canvas.getBoundingClientRect();
  const tile = pixelToTile(event.clientX - rect.left - camera.x, event.clientY - rect.top - camera.y);
  if (!tile) return;

  if (dragged) {
    dragged = false;
    return;
  }

  // Clicking one of our own units wakes it; clicking anywhere else sends the
  // woken unit there.
  const standing = (state.units || []).filter((unit) => unit.x === tile.x && unit.y === tile.y);
  const mine = standing.find((unit) => unit.mine);
  if (mine) {
    selectUnit(mine.id);
    showTab("tile");
    renderTilePanel(tile);
    return;
  }

  const city = cityAt(tile.x, tile.y);
  if (city) {
    selectedCityIndex = city.index;
    showTab("city");
    renderCities();
    renderTilePanel(tile);
    return;
  }

  if (selectedUnitId != null) {
    const unit = unitById(selectedUnitId);
    if (unit && unit.mine) {
      const enemy = standing.find((other) => !other.mine);
      if (enemy) {
        doAttack(unit.id, enemy.id);
        return;
      }
      walkTo(unit.id, tile.x, tile.y);
      renderTilePanel(tile);
      return;
    }
  }
  renderTilePanel(tile);
}

// One call moves a unit one step towards a tile, which is what the port's
// Unit.headTowards does; a far-away tile is therefore walked towards until the
// unit runs out of moves or arrives.
function walkTo(unitId, x, y) {
  for (let step = 0; step < 12; step++) {
    const before = unitById(unitId);
    if (!before || (before.x === x && before.y === y)) break;
    if (before.movesLeft <= 0) break;
    if (!call(api.moveUnit, unitId, x, y)) {
      setHint("That way is closed to this unit.");
      refresh();
      return;
    }
    const next = json(api.state);
    if (!next) break;
    state = next;
    const after = unitById(unitId);
    if (after) centreOnAfterMove(after);
    if (!after || after.movesLeft <= 0) break;
  }
  refresh(() => {
    const unit = unitById(unitId);
    if (unit) selectUnit(unit.id);
  });
}

function centreOnAfterMove(unit) {
  // keep the walker on screen without yanking the whole view about every step
  const { cx, cy } = tileCenter(unit.x, unit.y);
  const screenX = cx + camera.x;
  const screenY = cy + camera.y;
  const pad = 80;
  if (screenX < pad) camera.x += pad - screenX;
  if (screenX > canvas.clientWidth - pad) camera.x -= screenX - (canvas.clientWidth - pad);
  if (screenY < pad) camera.y += pad - screenY;
  if (screenY > canvas.clientHeight - pad) camera.y -= screenY - (canvas.clientHeight - pad);
}

function doAttack(attackerId, defenderId) {
  call(api.attack, attackerId, defenderId);
  refresh();
}

function selectUnit(id) {
  selectedUnitId = id;
  renderUnitBar();
  draw();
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
}

function renderPanels() {
  renderTopBar();
  renderUnitBar();
  renderTilePanel();
  renderCities();
  renderTechs();
  renderPolicies();
  renderLog();
}

function renderTopBar() {
  if (!state) return;
  const stats = state.stats || {};
  document.getElementById("stat-turn").textContent = `Turn ${state.turn}`;
  document.getElementById("stat-year").textContent = state.year < 0 ? `${-state.year} BC` : `${state.year} AD`;
  document.getElementById("stat-gold").textContent = `● ${Math.round(state.gold || 0)}`;
  document.getElementById("stat-science").textContent = `▲ ${round1(stats.science || 0)}`;
  document.getElementById("stat-culture").textContent = `♪ ${round1(stats.culture || 0)} / ${state.cultureNeededForNextPolicy || 0}`;
  const happy = document.getElementById("stat-happiness");
  const value = state.happiness || 0;
  happy.textContent = `☺ ${value}`;
  happy.classList.toggle("bad", value < 0);
  const tech = state.tech || {};
  document.getElementById("stat-tech").textContent = tech.current
    ? `Researching: ${tech.current} (${tech.turns} turns)`
    : "No research chosen";
}

function round1(value) {
  return Math.round(value * 10) / 10;
}

function renderUnitBar() {
  const bar = document.getElementById("unitbar");
  bar.innerHTML = "";
  const unit = selectedUnitId != null ? unitById(selectedUnitId) : null;
  if (!unit) return;

  const who = document.createElement("div");
  who.className = "who";
  who.innerHTML = `<b>${unit.name}</b> <span>${round1(unit.movesLeft)} moves · ${unit.health} hp</span>`;
  bar.appendChild(who);

  for (const action of unit.actions || []) {
    if (action.name === "Move unit" || action.name === "Stop movement") continue;
    const button = document.createElement("button");
    button.textContent = action.name;
    button.disabled = !action.enabled;
    button.onclick = () => {
      call(api.doAction, unit.id, action.name);
      refresh(() => {
        const still = unitById(unit.id);
        selectedUnitId = still ? unit.id : null;
      });
    };
    bar.appendChild(button);
  }

  const skip = document.createElement("button");
  skip.textContent = "Skip";
  skip.onclick = () => {
    selectedUnitId = null;
    const idle = (state.units || []).find(
      (other) => other.mine && other.movesLeft > 0,
    );
    refresh(() => (selectedUnitId = idle ? idle.id : null));
  };
  bar.appendChild(skip);
}

function renderTilePanel(tile) {
  const box = document.getElementById("tile-info");
  if (!tile) {
    box.innerHTML = `<p class="muted">Click a tile to see what is on it.</p>`;
    return;
  }
  const rows = [
    ["Position", `${tile.x}, ${tile.y}`],
    ["Terrain", tile.terrain || "—"],
  ];
  if (tile.feature) rows.push(["Feature", tile.feature]);
  if (tile.resource) rows.push(["Resource", tile.resource]);
  const improvement = improvementName(tile.improvement);
  if (improvement) rows.push(["Improvement", improvement]);
  const building = improvementName(tile.improvementInProgress);
  if (building)
    rows.push(["Building", `${building} (${tile.turnsToImprovement} turns)`]);
  if (tile.city) rows.push(["City", tile.city]);
  rows.push(["Owner", tile.owner || "nobody"]);
  if (tile.worked) rows.push(["Worked", "yes"]);
  if (!tile.visible) rows.push(["Remembered", "not in sight now"]);

  const standing = (state.units || []).filter((unit) => unit.x === tile.x && unit.y === tile.y);
  let html = `<h3>Tile</h3><table class="kv">`;
  for (const [label, value] of rows) html += `<tr><td class="muted">${label}</td><td>${escapeHtml(value)}</td></tr>`;
  html += `</table>`;
  if (standing.length) {
    html += `<h3>Standing here</h3><div class="list">`;
    for (const unit of standing) {
      html += `<button class="item" data-unit="${unit.id}">
        <span class="name">${escapeHtml(unit.name)}</span>
        <span class="cost">${unit.mine ? "ours" : "somebody else's"} · ${unit.health} hp · ${round1(unit.movesLeft)} moves</span>
      </button>`;
    }
    html += `</div>`;
  }
  box.innerHTML = html;
  box.querySelectorAll("[data-unit]").forEach((element) => {
    element.onclick = () => selectUnit(Number(element.dataset.unit));
  });
}

function renderCities() {
  const box = document.getElementById("city-info");
  const cities = state.cities || [];
  if (!cities.length) {
    box.innerHTML = `<h3>Cities</h3><p class="muted">No cities yet — found one with a settler.</p>`;
    return;
  }
  selectedCityIndex = Math.min(selectedCityIndex, cities.length - 1);
  const city = cities[selectedCityIndex];

  let html = `<h3>Cities</h3><div class="citiestrip">`;
  cities.forEach((other, index) => {
    html += `<button data-city="${index}" class="${index === selectedCityIndex ? "current" : ""}">${escapeHtml(other.name)}</button>`;
  });
  html += `</div>`;

  const stats = city.stats || {};
  html += `<table class="kv">
    <tr><td class="muted">Name</td><td>${escapeHtml(city.name)}${city.capital ? " (capital)" : ""}</td></tr>
    <tr><td class="muted">Population</td><td>${city.population}</td></tr>
    <tr><td class="muted">Food</td><td>${Math.round(city.foodStored)} / ${city.foodToGrow}</td></tr>
    <tr><td class="muted">Producing</td><td>${escapeHtml(city.current)} (${city.turnsToBuild} turns)</td></tr>
    <tr><td class="muted">Border growth</td><td>${Math.round(city.cultureStored)} / ${city.cultureToTile}</td></tr>
    <tr><td class="muted">Strength</td><td>${Math.round(city.strength)} (${city.health}/${city.maxHealth})</td></tr>
    <tr><td class="muted">Food</td><td>+${round1(stats.food || 0)}</td></tr>
    <tr><td class="muted">Production</td><td>+${round1(stats.production || 0)}</td></tr>
    <tr><td class="muted">Gold</td><td>+${round1(stats.gold || 0)}</td></tr>
    <tr><td class="muted">Science</td><td>+${round1(stats.science || 0)}</td></tr>
    <tr><td class="muted">Culture</td><td>+${round1(stats.culture || 0)}</td></tr>
  </table>`;

  const list = json(api.constructions, city.index) || [];
  html += `<h3>Production</h3><div class="list">`;
  for (const item of list) {
    const current = item.name === city.current;
    const affordable = Number.isFinite(item.gold) && item.gold > 0 && (state.gold || 0) >= item.gold;
    html += `<div>
      <button class="item ${current ? "current" : ""}" data-build="${escapeHtml(item.name)}" ${current ? "disabled" : ""}>
        <span class="name">${escapeHtml(item.name)}${item.wonder ? " ★" : ""}</span>
        <span class="cost">${item.turns} turns · ${item.cost} prod</span>
      </button>
      ${item.gold > 0 ? `<button class="item" data-buy="${escapeHtml(item.name)}" ${affordable ? "" : "disabled"} style="margin-top:2px">
        <span class="name">Buy for ${Math.round(item.gold)} gold</span></button>` : ""}
    </div>`;
  }
  html += `</div>`;

  const happy = city.happinessList || {};
  const reasons = Object.keys(happy);
  if (reasons.length) {
    html += `<h3>Happiness here</h3><div class="small">`;
    for (const reason of reasons) {
      const amount = Number(happy[reason]);
      html += `<div class="note"><span class="${amount < 0 ? "warn" : "ok"}">${amount >= 0 ? "+" : ""}${Math.round(amount)}</span> ${escapeHtml(reason)}</div>`;
    }
    html += `</div>`;
  }

  box.innerHTML = html;
  box.querySelectorAll("[data-city]").forEach((element) => {
    element.onclick = () => {
      selectedCityIndex = Number(element.dataset.city);
      renderCities();
    };
  });
  box.querySelectorAll("[data-build]").forEach((element) => {
    element.onclick = () => {
      const item = list.find((candidate) => candidate.name === element.dataset.build);
      call(api.setProduction, city.index, item ? item.type || item.name : element.dataset.build);
      refresh();
    };
  });
  box.querySelectorAll("[data-buy]").forEach((element) => {
    element.onclick = () => {
      const item = list.find((candidate) => candidate.name === element.dataset.buy);
      call(api.buy, city.index, item ? item.type || item.name : element.dataset.buy);
      refresh();
    };
  });
}

function renderTechs() {
  const box = document.getElementById("tech-info");
  const techs = json(api.techs) || [];
  const researching = (state.tech || {}).current;
  const sorted = [...techs].sort((a, b) => a.era - b.era || a.cost - b.cost);
  let html = `<h3>Research</h3>`;
  html += `<p class="small muted">${state.freeTechs ? `${state.freeTechs} free tech${state.freeTechs > 1 ? "s" : ""} waiting.` : "Pick one technology to work towards."}</p>`;
  html += `<div class="list">`;
  for (const tech of sorted) {
    if (tech.researched) continue;
    const current = tech.name === researching;
    html += `<button class="item ${current ? "current" : ""}" data-tech="${escapeHtml(tech.type)}" ${tech.canResearch && !current ? "" : "disabled"}>
      <span class="name">${escapeHtml(tech.name)}</span>
      <span class="cost">${tech.cost} · ${tech.turns} turns</span>
    </button>`;
  }
  html += `</div>`;
  const done = sorted.filter((tech) => tech.researched);
  if (done.length) {
    html += `<h3>Researched</h3><div class="small muted">${done.map((tech) => escapeHtml(tech.name)).join(", ")}</div>`;
  }
  box.innerHTML = html;
  box.querySelectorAll("[data-tech]").forEach((element) => {
    element.onclick = () => {
      call(api.chooseTech, element.dataset.tech);
      refresh();
    };
  });
}

function renderPolicies() {
  const box = document.getElementById("policy-info");
  const branches = json(api.policies) || [];
  let html = `<h3>Social policies</h3>`;
  html += `<p class="small muted">${state.canAdoptPolicy ? "A policy can be adopted now." : `Culture stored ${round1(state.stats ? state.stats.culture : 0)} per turn; ${state.cultureNeededForNextPolicy} needed for the next policy.`}</p>`;
  for (const branch of branches) {
    html += `<div class="branch"><h4>${escapeHtml(branch.name)}${branch.adopted ? ' <span class="taken">adopted</span>' : ""}</h4>`;
    if (branch.description) html += `<div class="small muted">${escapeHtml(branch.description)}</div>`;
    html += `<div class="list">`;
    for (const policy of branch.policies || []) {
      html += `<button class="item ${policy.adopted ? "current" : ""}" data-policy="${escapeHtml(policy.name)}" ${policy.adopted || !state.canAdoptPolicy ? "disabled" : ""}>
        <span class="name">${escapeHtml(policy.name)}</span>
        <span class="cost">${escapeHtml((policy.requires || []).join(", ") || "free")}</span>
      </button>`;
      if (policy.description) html += `<div class="small muted" style="margin:-2px 0 6px 4px">${escapeHtml(policy.description)}</div>`;
    }
    html += `</div></div>`;
  }
  box.innerHTML = html;
  box.querySelectorAll("[data-policy]").forEach((element) => {
    element.onclick = () => {
      call(api.adoptPolicy, element.dataset.policy);
      refresh();
    };
  });
}

function renderLog() {
  const box = document.getElementById("log-info");
  const notes = state.notifications || [];
  if (!notes.length) {
    box.innerHTML = `<h3>What happened</h3><p class="muted">Nothing yet.</p>`;
    return;
  }
  let html = `<h3>What happened</h3><div>`;
  for (const note of [...notes].reverse()) {
    const clickable = note.x != null;
    html += `<div class="note ${clickable ? "clickable" : ""}" ${clickable ? `data-goto="${note.x},${note.y}"` : ""}>${escapeHtml(note.text)}</div>`;
  }
  html += `</div>`;
  box.innerHTML = html;
  box.querySelectorAll("[data-goto]").forEach((element) => {
    element.onclick = () => {
      const [x, y] = element.dataset.goto.split(",").map(Number);
      centreOn(x, y);
      draw();
    };
  });
}

function escapeHtml(text) {
  return String(text).replace(/[&<>"']/g, (char) => ({
    "&": "&amp;",
    "<": "&lt;",
    ">": "&gt;",
    '"': "&quot;",
    "'": "&#39;",
  }[char]));
}

// ------------------------------------------------------------------ ui -----

function wire() {
  document.querySelectorAll("#tabs button").forEach((tab) => {
    tab.onclick = () => showTab(tab.dataset.tab);
  });

  document.getElementById("btn-next").onclick = () => {
    call(api.nextTurn);
    selectedUnitId = null;
    refresh(() => focusCapital());
  };

  document.getElementById("btn-new").onclick = () => {
    const difficulty = document.getElementById("difficulty").value;
    json(api.newGame, Math.floor(Math.random() * 1e9));
    if (difficulty) call(api.setDifficulty, difficulty);
    selectedCityIndex = 0;
    refresh(() => focusCapital());
  };

  document.getElementById("difficulty").onchange = (event) => {
    call(api.setDifficulty, event.target.value);
    refresh();
  };

  document.getElementById("btn-save").onclick = () => {
    const text = json(api.save);
    if (!text) return;
    localStorage.setItem(SAVE_KEY, typeof text === "string" ? text : JSON.stringify(text));
    setHint("Saved in this browser.");
  };

  document.getElementById("btn-load").onclick = () => {
    const saved = localStorage.getItem(SAVE_KEY);
    if (!saved) {
      setHint("There is no saved game in this browser yet.");
      return;
    }
    const loaded = json(api.load, saved);
    if (!loaded || loaded.error) {
      setHint("That save could not be read: " + ((loaded && loaded.error) || "unknown reason"));
      return;
    }
    refresh(() => focusCapital());
  };

  canvas.addEventListener("mousedown", (event) => {
    dragging = true;
    dragged = false;
    dragFrom = { x: event.clientX, y: event.clientY, cameraX: camera.x, cameraY: camera.y };
  });
  window.addEventListener("mousemove", (event) => {
    if (dragging && dragFrom) {
      const dx = event.clientX - dragFrom.x;
      const dy = event.clientY - dragFrom.y;
      if (Math.abs(dx) > 3 || Math.abs(dy) > 3) {
        dragged = true;
        camera.x = dragFrom.cameraX + dx;
        camera.y = dragFrom.cameraY + dy;
        draw();
      }
      return;
    }
    const rect = canvas.getBoundingClientRect();
    const tile = pixelToTile(event.clientX - rect.left - camera.x, event.clientY - rect.top - camera.y);
    if (tile && (!hovered || tile.x !== hovered.x || tile.y !== hovered.y)) {
      hovered = tile;
      draw();
    }
  });
  window.addEventListener("mouseup", () => {
    dragging = false;
  });
  canvas.addEventListener("click", onClick);
  canvas.addEventListener(
    "wheel",
    (event) => {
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
    },
    { passive: false },
  );

  window.addEventListener("keydown", (event) => {
    if (event.key === "Enter") document.getElementById("btn-next").click();
    if (event.key === "Escape") {
      selectedUnitId = null;
      draw();
      renderUnitBar();
    }
    if (event.key === "n") {
      const idle = (state.units || []).find(
        (unit) => unit.mine && unit.movesLeft > 0,
      );
      if (idle) {
        centreOn(idle.x, idle.y);
        refresh(() => selectUnit(idle.id));
      }
    }
  });

  window.addEventListener("resize", draw);
}

function focusCapital() {
  if (!state) return;
  const cities = state.cities || [];
  const start = cities[0] || (state.units || [])[0];
  if (start) {
    centreOn(start.x, start.y);
    draw();
  }
}

// ---------------------------------------------------------------- start ----

async function main() {
  try {
    await boot();
  } catch (err) {
    document.getElementById("loading").textContent = "The game could not be loaded: " + err.message;
    return;
  }

  const select = document.getElementById("difficulty");
  const difficulties = json(api.difficulties) || [];
  select.innerHTML = "";
  for (const difficulty of difficulties) {
    const option = document.createElement("option");
    option.value = difficulty.name;
    option.textContent = difficulty.name;
    select.appendChild(option);
  }
  select.value = "Chieftain";

  wire();
  json(api.newGame, Math.floor(Math.random() * 1e9));
  refresh(() => focusCapital());
  document.getElementById("loading").classList.add("hidden");
  setHint("Click a unit, then click where it should go. Enter ends the turn.");
}

main();

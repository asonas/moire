const settingsButton = document.querySelector("#settingsButton");
const settingsDialog = document.querySelector("#settingsDialog");
const scopeCanvases = Array.from(document.querySelectorAll(".scope-canvas"));

settingsButton.addEventListener("click", () => settingsDialog.showModal());

function formatValue(value, unit) {
  if (unit === " Hz" && value >= 1000) return `${(value / 1000).toFixed(1)} kHz`;
  if (unit === "s") return `${value.toFixed(3)}s`;
  if (Math.abs(value) >= 10) return `${value.toFixed(0)}${unit}`;
  return `${value.toFixed(2)}${unit}`;
}

function setupKnob(source) {
  const min = Number(source.dataset.min);
  const max = Number(source.dataset.max);
  const unit = source.dataset.unit ?? "";
  const label = source.dataset.label ?? "";
  const initial = Number(source.dataset.value);
  let value = initial;
  let startY = 0;
  let startValue = 0;

  source.className = `knob-control ${source.className.replace("knob", "").trim()}`;
  source.innerHTML = `
    <div class="dial"></div>
    <div class="knob-label">${label}</div>
    <div class="knob-value"></div>
  `;

  const valueEl = source.querySelector(".knob-value");
  const update = () => {
    const normalized = Math.max(0, Math.min(1, (value - min) / (max - min)));
    source.style.setProperty("--angle", `${normalized * 290}deg`);
    valueEl.textContent = formatValue(value, unit);
  };

  source.addEventListener("pointerdown", (event) => {
    source.setPointerCapture(event.pointerId);
    source.classList.add("editing");
    startY = event.clientY;
    startValue = value;
  });
  source.addEventListener("pointermove", (event) => {
    if (!source.hasPointerCapture(event.pointerId)) return;
    const delta = startY - event.clientY;
    value = Math.max(min, Math.min(max, startValue + delta * (max - min) / 180));
    update();
  });
  source.addEventListener("dblclick", () => {
    value = initial;
    update();
  });
  source.addEventListener("pointerup", () => source.classList.remove("editing"));
  source.addEventListener("pointercancel", () => source.classList.remove("editing"));
  update();
}

document.querySelectorAll(".knob").forEach(setupKnob);

function drawScope(time) {
  scopeCanvases.forEach((canvas, index) => {
    const context = canvas.getContext("2d");
    const phase = Number(canvas.dataset.phase ?? 0);
    drawOneScope(context, canvas.width, canvas.height, time * 0.001 + phase, index);
  });
  requestAnimationFrame(drawScope);
}

function drawOneScope(ctx, width, height, phase, index) {
  ctx.clearRect(0, 0, width, height);
  ctx.fillStyle = "#07101a";
  ctx.fillRect(0, 0, width, height);
  ctx.strokeStyle = "rgba(255,255,255,0.08)";
  ctx.lineWidth = 1;
  ctx.beginPath();
  ctx.moveTo(0, height * 0.5);
  ctx.lineTo(width, height * 0.5);
  ctx.stroke();
  const colors = ["#74d9ff", "#ffb86b", "#5ee39b", "#b989ff"];
  drawWave(ctx, width, height, colors[index] ?? "#74d9ff", height * 0.5, 0.85, phase);
}

function drawWave(ctx, width, height, color, centerY, amp, phase) {
  ctx.strokeStyle = color;
  ctx.lineWidth = 2;
  ctx.beginPath();
  for (let x = 0; x < width; x += 1) {
    const t = x / width;
    const y =
      centerY +
      Math.sin(t * Math.PI * 8 + phase * 4) * height * 0.24 * amp +
      Math.sin(t * Math.PI * 17 + phase * 2) * height * 0.055 * amp;
    if (x === 0) ctx.moveTo(x, y);
    else ctx.lineTo(x, y);
  }
  ctx.stroke();
}

requestAnimationFrame(drawScope);

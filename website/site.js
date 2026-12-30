const select = (selector) => document.querySelector(selector);
const menu = select("#menu");
function setMenu(open) {
  menu.setAttribute("aria-expanded", String(open));
  select("#nav").classList.toggle("open", open);
}
menu.onclick = () => setMenu(menu.getAttribute("aria-expanded") !== "true");
document.addEventListener("click", (event) => {
  if (!menu.contains(event.target)) setMenu(false);
});
document.addEventListener("keydown", (event) => {
  if (event.key === "Escape") setMenu(false);
});

const descriptions = {
  playground: "Huffman Lab tracing a byte through the tree",
  decompression: "Verified archive and recovered file in Decompression",
  "network-center": "Network Center with a two-way message exchange",
};
const views = document.querySelectorAll("[data-view]");
views.forEach((button) => {
  button.onclick = () => {
    for (const item of views)
      item.setAttribute("aria-pressed", String(item === button));
    const name = button.dataset.view;
    select("#view").src = "product/" + name + "-dark.png";
    select("#view").alt = descriptions[name];
  };
});

const viewer = select("#viewer");
const video = viewer.querySelector("video");
const photo = viewer.querySelector("img");
const frame = select("#photo-wrap");
const zoom = select("#zoom");
function toggleMedia(isVideo) {
  frame.hidden = photo.hidden = zoom.hidden = isVideo;
  select("#chapters").hidden = video.hidden = !isVideo;
  frame.classList.remove("zoomed");
  zoom.textContent = "Zoom in";
}
zoom.onclick = () => {
  const enlarged = frame.classList.toggle("zoomed");
  zoom.textContent = enlarged ? "Fit image" : "Zoom in";
  frame.scrollLeft = (frame.scrollWidth - frame.clientWidth) / 2;
};
photo.onclick = zoom.onclick;
document.querySelectorAll("[data-at]").forEach((button) => {
  button.onclick = () => {
    video.currentTime = Number(button.dataset.at);
    video.play().catch(() => {});
  };
});
video.ontimeupdate = () => {
  const buttons = Array.from(document.querySelectorAll("[data-at]"));
  const current = buttons
    .filter((button) => Number(button.dataset.at) <= video.currentTime)
    .pop();
  for (const button of buttons)
    button.setAttribute("aria-current", String(button === current));
};
document.querySelectorAll("[data-large]").forEach((button) => {
  button.onclick = () => {
    const image = button.querySelector("img");
    photo.src = image.src;
    photo.alt = image.alt;
    toggleMedia(false);
    viewer.showModal();
  };
});
select("#watch").onclick = () => {
  toggleMedia(true);
  viewer.showModal();
  video.play().catch(() => {
    /* Native controls remain available. */
  });
};
select("#close").onclick = () => viewer.close();
viewer.onclick = (event) => {
  if (event.target === viewer) viewer.close();
};
viewer.onclose = () => video.pause();

const input = select("#input");
const tree = select("#tree");
const play = select("#play");
let steps = [],
  position = 0,
  timer;
let branches = new Map();

function symbol(byte) {
  if (byte === 32) return "Space";
  if (byte >= 33 && byte <= 126) return String.fromCharCode(byte);
  return "0x" + byte.toString(16).toUpperCase().padStart(2, "0");
}

// Website tree - draw the browser demo's canonical codes as branches.
function drawTree(leaves) {
  tree.replaceChildren();
  branches.clear();
  if (!leaves.length) return;
  const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
  svg.setAttribute("role", "img");
  svg.setAttribute(
    "aria-label",
    "Canonical Huffman tree. Circles show counts and leaves show bytes.",
  );
  tree.append(svg);
  function add(tag, attrs, label) {
    const shape = document.createElementNS(svg.namespaceURI, tag);
    for (const [key, value] of Object.entries(attrs))
      shape.setAttribute(key, value);
    if (label !== undefined) shape.textContent = label;
    svg.append(shape);
    return shape;
  }
  // Walk the assigned codes to show the same paths the decoder follows.
  const root = { count: 0, path: "" };
  const width = Math.max(300, leaves.length * 74);
  const depth = leaves.at(-1).length;
  const height = 56 + 68 * depth;
  svg.style.width = width + "px";
  svg.setAttribute("viewBox", "0 0 " + width + " " + height);
  svg.style.minWidth =
    Math.min(width, Math.max(230, leaves.length * 54)) + "px";
  leaves.forEach((leaf, i) => {
    let node = root;
    node.count += leaf.count;
    for (const bit of leaf.code) {
      node[bit] ??= { path: node.path + bit, count: 0 };
      node = node[bit];
      node.count += leaf.count;
    }
    node.label = symbol(leaf.byte);
    node.x = ((i + 0.5) * width) / leaves.length;
  });
  function place(node) {
    const children = [node[0], node[1]].filter(Boolean);
    children.forEach(place);
    node.x ??= (children[0].x + children.at(-1).x) / 2;
    node.y = 28 + node.path.length * 68;
    branches.set(node.path, node);
  }
  place(root);
  for (const node of branches.values()) {
    if (!node.path) continue;
    const parent = branches.get(node.path.slice(0, -1));
    node.edge = add("line", {
      x1: parent.x,
      y1: parent.y,
      x2: node.x,
      y2: node.y,
    });
    add(
      "text",
      { x: (parent.x + node.x) / 2, y: node.y - 34, class: "digit" },
      node.path.at(-1),
    );
  }
  for (const node of branches.values()) {
    const { x, y, label, count } = node;
    node.shape = label
      ? add("rect", { x: x - 33, y: y - 16, width: 66, height: 32, rx: 9 })
      : add("circle", { cx: x, cy: y, r: 19 });
    add("text", { x, y }, label ?? count);
  }
}

// Website bit trace - show the selected step in the browser visualization.
function showStep(index) {
  position = index;
  const step = steps[position];
  select("#seek").value = position;
  const end = position === steps.length - 1;
  select("#prev").disabled = !position;
  select("#next").disabled = !step || end;
  play.disabled = !step || steps.length < 2;
  play.textContent = timer ? "Pause" : end && step ? "Replay" : "Play";
  select("#counter").textContent = step
    ? "Byte " + (position + 1) + " / " + steps.length
    : "";
  select("#readout").textContent = step
    ? symbol(step.byte) + "  →  " + step.code
    : "Waiting for input";
  for (const node of branches.values()) {
    const active = step.code.startsWith(node.path);
    node.edge?.classList.toggle("lit", active);
    node.shape.classList.toggle("lit", active);
  }
  const current = select("#bits").children[position];
  if (!current) return;
  select("#bits .current")?.classList.remove("current");
  current.classList.add("current");
  const bits = select("#bits");
  bits.scrollTop =
    current.offsetTop - bits.clientHeight / 2 + current.clientHeight / 2;
  const leaf = branches.get(step.code).shape.getBoundingClientRect();
  tree.scrollLeft +=
    leaf.left +
    leaf.width / 2 -
    tree.getBoundingClientRect().left -
    tree.clientWidth / 2;
  tree.scrollTop +=
    leaf.top +
    leaf.height / 2 -
    tree.getBoundingClientRect().top -
    tree.clientHeight +
    40;
  select("#codes .current")?.classList.remove("current");
  const row = select("#codes").querySelector('[data-byte="' + step.byte + '"]');
  row.classList.add("current");
  select(".list").scrollTop = row.offsetTop - 60;
}
function pause() {
  clearInterval(timer);
  timer = null;
}
play.onclick = () => {
  if (timer) {
    pause();
    showStep(position);
    return;
  }
  if (position === steps.length - 1) position = 0;
  timer = setInterval(() => {
    if (position === steps.length - 2) pause();
    showStep(position + 1);
  }, 850);
  showStep(position);
};
select("#prev").onclick = () => {
  pause();
  showStep(position - 1);
};
select("#next").onclick = () => {
  pause();
  showStep(position + 1);
};
function update() {
  pause();
  const { leaves, bits, size } = encodeSample(input.value);
  const codes = new Map(leaves.map((leaf) => [leaf.byte, leaf.code]));
  steps = Array.from(new TextEncoder().encode(input.value), (byte) => ({
    byte,
    code: codes.get(byte),
  }));
  select("#seek").max = Math.max(0, steps.length - 1);
  select("#seek").disabled = steps.length < 2;
  select("#stats").textContent = size
    ? size * 8 + " original bits  →  " + bits.length + " encoded bits"
    : "Type a message to begin.";
  select("#bits").replaceChildren(
    ...steps.map(({ byte, code }, index) => {
      const span = document.createElement("span");
      span.textContent = code;
      span.title = "Byte " + (index + 1) + " · " + symbol(byte);
      span.onclick = () => {
        pause();
        showStep(index);
      };
      return span;
    }),
  );
  const table = select("#codes");
  table.replaceChildren();
  for (const { byte, count, code } of leaves) {
    const row = table.insertRow();
    row.dataset.byte = byte;
    for (const value of [symbol(byte), count, code])
      row.insertCell().textContent = value;
  }
  drawTree(leaves);
  showStep(0);
}
select("#seek").oninput = (event) => {
  pause();
  showStep(Number(event.target.value));
};
input.oninput = update;
select("#reset").onclick = () => {
  input.value = input.defaultValue;
  update();
};
document.querySelectorAll(".examples button").forEach((button) => {
  button.onclick = () => {
    input.value = button.textContent.trim();
    update();
  };
});
update();

import * as THREE from './vendor/three.module.js';
import { agentModel } from './agent-models.js';
import { localAgents } from './local-agents.js';
import { LOOKS } from './drill.js';

const $ = (id) => document.getElementById(id);
const stage = $('stage');
const select = $('character');
const loading = $('loading');
const status = $('status');
const colors = { head: 0xffb65c, body: 0x5dc4ff, legs: 0x78df9b };
const names = { head: 'Head', body: 'Body + arms', legs: 'Legs + feet' };
const canvasColors = { head: '#ffb65c', body: '#5dc4ff', legs: '#78df9b' };
const data = await fetch('./hitbox-stand.json').then((response) => {
  if (!response.ok) throw new Error(`Hitbox data: HTTP ${response.status}`);
  return response.json();
});
if (data.shapes.length !== 22) throw new Error('Expected 22 shot volumes');

for (const a of await localAgents) LOOKS.push([a.id, a.name]);
for (const [id, label] of LOOKS) select.add(new Option(label, id));
const renderer = new THREE.WebGLRenderer({ antialias: true, alpha: true });
renderer.setPixelRatio(Math.min(devicePixelRatio || 1, 2));
renderer.outputColorSpace = THREE.SRGBColorSpace;
stage.prepend(renderer.domElement);
const scene = new THREE.Scene();
scene.add(new THREE.HemisphereLight(0xe9f4ff, 0x4d5966, 2.2));
const key = new THREE.DirectionalLight(0xffffff, 2.1); key.position.set(-2, 4, -4); scene.add(key);
const rim = new THREE.DirectionalLight(0x91d8f1, 1.1); rim.position.set(3, 2, 3); scene.add(rim);
const camera = new THREE.PerspectiveCamera(34, 1, 0.01, 100);
const turntable = new THREE.Group(); scene.add(turntable);

const floor = new THREE.Mesh(new THREE.CircleGeometry(0.82, 64), new THREE.MeshBasicMaterial({ color: 0x243c50, transparent: true, opacity: 0.55, depthWrite: false }));
floor.rotation.x = -Math.PI / 2; floor.position.y = 0.002; scene.add(floor);
const groundRing = new THREE.Mesh(new THREE.RingGeometry(0.83, 0.84, 64), new THREE.MeshBasicMaterial({ color: 0x56889b, side: THREE.DoubleSide }));
groundRing.rotation.x = -Math.PI / 2; groundRing.position.y = 0.004; scene.add(groundRing);
const ruler = new THREE.Group(); scene.add(ruler);
const rulerLine = new THREE.Line(new THREE.BufferGeometry().setFromPoints([new THREE.Vector3(-0.83, 0, 0), new THREE.Vector3(-0.83, 2, 0)]), new THREE.LineBasicMaterial({ color: 0x7291a3, transparent: true, opacity: 0.55 }));
ruler.add(rulerLine);
for (let i = 0; i <= 20; i++) {
  const y = i / 10, width = i % 5 === 0 ? 0.1 : 0.045;
  ruler.add(new THREE.Line(new THREE.BufferGeometry().setFromPoints([new THREE.Vector3(-0.83, y, 0), new THREE.Vector3(-0.83 + width, y, 0)]), rulerLine.material));
}

let activeZone = 'all', activeShape = -1, modelMesh = null, modelMaterial = null, loadId = 0;
let yaw = 0, pitch = 0, distance = 3.9;
const volumes = data.shapes.map((shape, index) => {
  let geometry;
  if (shape.kind === 'sphere') geometry = new THREE.SphereGeometry(shape.radius, 18, 12);
  else if (shape.kind === 'capsule') geometry = new THREE.CapsuleGeometry(shape.radius, shape.halfLength * 2, 6, 12);
  else geometry = new THREE.BoxGeometry(shape.half.x * 2, shape.half.y * 2, shape.half.z * 2);
  const fill = new THREE.Mesh(geometry, new THREE.MeshBasicMaterial({ color: colors[shape.zone], side: THREE.DoubleSide, transparent: true, opacity: 0.18, depthTest: false, depthWrite: false }));
  const wire = new THREE.Mesh(geometry, new THREE.MeshBasicMaterial({ color: colors[shape.zone], wireframe: true, transparent: true, opacity: 0.5, depthTest: false, depthWrite: false }));
  const group = new THREE.Group();
  group.position.set(shape.center.x, shape.center.y, shape.center.z);
  group.quaternion.fromArray(shape.q);
  fill.renderOrder = 2; wire.renderOrder = 3;
  group.add(fill, wire); turntable.add(group);
  return { group, fill, wire, index };
});

const counts = Object.fromEntries(Object.keys(names).map((zone) => [zone, data.shapes.filter((shape) => shape.zone === zone).length]));
for (const zone of ['all', 'head', 'body', 'legs']) {
  const button = document.createElement('button');
  button.type = 'button';
  button.dataset.zone = zone;
  button.style.setProperty('--swatch', zone === 'all' ? '#d6e3ea' : canvasColors[zone]);
  button.innerHTML = `${zone === 'all' ? 'All' : names[zone]}<small>${zone === 'all' ? data.shapes.length : counts[zone]} shapes</small>`;
  button.addEventListener('click', () => { activeZone = zone; activeShape = -1; updateSelection(); });
  $('zones').append(button);
}
for (const [index, shape] of data.shapes.entries()) {
  const button = document.createElement('button');
  button.type = 'button';
  button.dataset.shape = String(index);
  button.style.setProperty('--swatch', canvasColors[shape.zone]);
  button.innerHTML = `<i></i>${shape.bone} · ${shape.kind}`;
  button.title = `${shape.zone} / ${shape.bone} / ${shape.kind}`;
  button.addEventListener('click', () => { activeShape = activeShape === index ? -1 : index; activeZone = activeShape < 0 ? 'all' : shape.zone; updateSelection(); });
  $('shapes').append(button);
}
function updateSelection() {
  for (const { group, fill, wire, index } of volumes) {
    const shape = data.shapes[index];
    group.visible = activeShape >= 0 ? index === activeShape : activeZone === 'all' || shape.zone === activeZone;
    fill.material.opacity = activeShape === index ? 0.45 : 0.18;
    wire.material.opacity = activeShape === index ? 0.95 : 0.5;
  }
  for (const button of $('zones').children) button.classList.toggle('active', activeShape < 0 && button.dataset.zone === activeZone);
  for (const button of $('shapes').children) button.classList.toggle('active', Number(button.dataset.shape) === activeShape);
  $('shape-count').textContent = activeShape >= 0 ? '1 / 22' : activeZone === 'all' ? '22' : String(counts[activeZone]);
  render();
}
function setOpacity() {
  const opacity = Number($('mesh-opacity').value) / 100;
  $('mesh-value').textContent = `${Math.round(opacity * 100)}%`;
  if (modelMaterial) { modelMaterial.opacity = opacity; modelMaterial.transparent = opacity < 1; modelMaterial.depthWrite = opacity === 1; modelMaterial.needsUpdate = true; }
  render();
}
$('mesh-opacity').addEventListener('input', setOpacity);

async function showCharacter(index) {
  index = (index + LOOKS.length) % LOOKS.length;
  select.selectedIndex = index;
  $('position').textContent = `${index + 1} / ${LOOKS.length}`;
  loading.hidden = false; loading.textContent = `Loading ${LOOKS[index][1]}…`;
  status.textContent = `Loading ${LOOKS[index][1]} standing mesh`;
  const request = ++loadId;
  try {
    const model = await agentModel(LOOKS[index][0], false);
    if (request !== loadId) return;
    if (modelMesh) { turntable.remove(modelMesh); modelMaterial.dispose(); modelMesh = modelMaterial = null; }
    if (!model) throw new Error('No standing mesh for this look');
    modelMaterial = model.material.clone();
    modelMesh = new THREE.Mesh(model.geometry, modelMaterial);
    modelMesh.renderOrder = 1;
    turntable.add(modelMesh);
    setOpacity();
    // The shared source material receives its texture asynchronously.
    const checkTexture = () => {
      if (request !== loadId || !modelMaterial) return;
      if (model.material.map && modelMaterial.map !== model.material.map) {
        modelMaterial.map = model.material.map;
        modelMaterial.needsUpdate = true;
        render();
      } else if (!model.material.map) setTimeout(checkTexture, 120);
    };
    checkTexture();
    status.textContent = `${LOOKS[index][1]} · standing · ${data.shapes.length} game hitboxes`;
    loading.hidden = true;
    render();
  } catch (error) {
    if (request !== loadId) return;
    loading.textContent = `Could not load ${LOOKS[index][1]}`;
    status.textContent = String(error.message || error);
    console.error(error);
  }
}
select.addEventListener('change', () => showCharacter(select.selectedIndex));
$('previous').addEventListener('click', () => showCharacter(select.selectedIndex - 1));
$('next').addEventListener('click', () => showCharacter(select.selectedIndex + 1));
document.addEventListener('keydown', (event) => {
  if (event.target === select || event.target?.tagName === 'INPUT') return;
  if (event.key === 'ArrowLeft') showCharacter(select.selectedIndex - 1);
  if (event.key === 'ArrowRight') showCharacter(select.selectedIndex + 1);
});
for (const button of document.querySelectorAll('[data-view]')) button.addEventListener('click', () => {
  const view = button.dataset.view;
  yaw = view === 'front' ? 0 : view === 'side' ? Math.PI / 2 : Math.PI;
  pitch = 0;
  updateViewButtons(); render();
});
function updateViewButtons() {
  for (const button of document.querySelectorAll('[data-view]')) {
    const angle = button.dataset.view === 'front' ? 0 : button.dataset.view === 'side' ? Math.PI / 2 : Math.PI;
    button.classList.toggle('active', Math.abs(Math.atan2(Math.sin(yaw - angle), Math.cos(yaw - angle))) < 0.04 && Math.abs(pitch) < 0.04);
  }
}
let dragging = false, lastX = 0, lastY = 0;
stage.addEventListener('pointerdown', (event) => { if (event.target !== renderer.domElement) return; dragging = true; lastX = event.clientX; lastY = event.clientY; stage.setPointerCapture(event.pointerId); });
stage.addEventListener('pointermove', (event) => { if (!dragging) return; yaw += (event.clientX - lastX) * 0.01; pitch = Math.max(-0.5, Math.min(0.5, pitch + (event.clientY - lastY) * 0.005)); lastX = event.clientX; lastY = event.clientY; updateViewButtons(); render(); });
stage.addEventListener('pointerup', () => { dragging = false; });
stage.addEventListener('pointercancel', () => { dragging = false; });
stage.addEventListener('wheel', (event) => { event.preventDefault(); distance = Math.max(2.6, Math.min(6.5, distance * (event.deltaY > 0 ? 1.08 : 0.92))); render(); }, { passive: false });

function render() {
  const width = Math.max(1, stage.clientWidth), height = Math.max(1, stage.clientHeight);
  if (renderer.domElement.width !== Math.round(width * renderer.getPixelRatio()) || renderer.domElement.height !== Math.round(height * renderer.getPixelRatio())) renderer.setSize(width, height, false);
  camera.aspect = width / height;
  camera.position.set(0, 1.05 + Math.sin(pitch) * distance, -Math.cos(pitch) * distance);
  camera.lookAt(0, 1.05, 0);
  camera.updateProjectionMatrix();
  turntable.rotation.y = yaw;
  renderer.render(scene, camera);
}
new ResizeObserver(render).observe(stage);
updateSelection();
showCharacter(0);

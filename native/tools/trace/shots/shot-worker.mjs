// Appended to upstream's worker-game-entry.mjs by patch-shot.cjs. Runs inside the
// game worker. Draws the map and optional idle viewmodel for each pose and posts
// a PNG of the canvas drawing buffer to the receiver started by shot-main.cjs.

const shotUp = [0, 1, 0];

function shotPose(eye, yaw, pitch) {
  // openVaim app/site/next/js/CnrSARj_.js CC (f74986c): forward =
  // (-sin(yaw)cos(pitch), sin(pitch), -cos(yaw)cos(pitch)).
  const flat = Math.cos(pitch);
  return {
    x: eye[0] - Math.sin(yaw) * flat,
    y: eye[1] + Math.sin(pitch),
    z: eye[2] - Math.cos(yaw) * flat,
  };
}

function shotPixelBytes(stage) {
  const gl = stage.renderer.getContext();
  if (gl.isContextLost()) throw Error("WebGL context was lost before the capture");
  if (stage.renderer.getRenderTarget() !== null) {
    throw Error("Shot render left a render target bound");
  }
  const width = gl.drawingBufferWidth;
  const height = gl.drawingBufferHeight;
  const rgba = new Uint8Array(width * height * 4);
  gl.readPixels(0, 0, width, height, gl.RGBA, gl.UNSIGNED_BYTE, rgba);
  const row = width * 4;
  const flipped = new Uint8Array(rgba.length);
  for (let y = 0; y < height; y += 1) {
    flipped.set(rgba.subarray((height - 1 - y) * row, (height - y) * row), y * row);
  }
  return { width, height, data: flipped };
}

async function shotPng(stage) {
  const { width, height, data } = shotPixelBytes(stage);
  const canvas = new OffscreenCanvas(width, height);
  const context = canvas.getContext("2d");
  if (!context) throw Error("OffscreenCanvas 2D context is unavailable");
  context.putImageData(new ImageData(new Uint8ClampedArray(data.buffer), width, height), 0, 0);
  const blob = await canvas.convertToBlob({ type: "image/png" });
  return new Uint8Array(await blob.arrayBuffer());
}

async function shotPost(options, name, bytes) {
  const url = "/aimval-shot-upload?token=" + encodeURIComponent(options.token)
    + "&name=" + encodeURIComponent(name);
  const response = await fetch(url, { method: "POST", body: bytes });
  if (!response.ok) throw Error("Shot upload failed: " + response.status);
  return response.status;
}

async function runShot(doc, poses, options) {
  if (globalThis.__aimShotRan) throw Error("This worker already rendered shots");
  globalThis.__aimShotRan = true;
  instance.setOpening([]);
  if (doc.environment.map) await core.gu.loadMapCollision(doc.environment.map);
  instance.engine.loadScene(doc);
  // Lock only the virtual canvas in worker-game-dom; the host never locks the pointer.
  dom.dispatch("pointerlockchange", { locked: true });
  await instance.engine.restart();
  // Freeze the round. The scene stays prepared; only our explicit renders run.
  settings.phase.current = "paused";

  const scene = globalThis.__aimWorkerScene;
  const stage = scene?.stage;
  if (!stage?.renderer) throw Error("Worker render stage is unavailable");
  stage.setLowLatency(false);
  stage.setShadowsEnabled(false);

  let model;
  if (options.viewmodel) {
    const { a: load, c: create } = await import("/_assets/r20261021-1/next/js/DXHU7cEs.js");
    globalThis.__aimPlayerModel = "phoenix";
    globalThis.__aimPhantomSkin = "default";
    const id = options.viewmodel === "vandal" ? "default-vandal" : options.viewmodel;
    const pack = await load(id, { jett: false });
    if (!pack) throw Error("Upstream viewmodel failed to load: " + id);
    model = create(pack);
    model.setFovHorizontal(70);
    const layer = model.fxLayer();
    await stage.renderer.compileAsync(layer.scene, layer.camera);
  }

  const results = [];
  for (const [index, pose] of poses.entries()) {
    stage.applyEnvironment(pose.environment);
    stage.setAspectRatio(16 / 9);
    stage.setZoom(1);
    const camera = stage.camera;
    camera.up.set(shotUp[0], shotUp[1], shotUp[2]);
    camera.position.set(pose.eye[0], pose.eye[1], pose.eye[2]);
    const forward = shotPose(pose.eye, pose.yaw, pose.pitch);
    camera.lookAt(forward.x, forward.y, forward.z);
    camera.updateProjectionMatrix();
    camera.updateMatrixWorld(true);
    // Disable culling for a complete, reproducible draw at this pose.
    stage.mapInstanceVisibility?.setEnabled(false);
    stage.mapSectionVisibility?.setEnabled(false);
    stage.corrodeRangeVisibility?.setEnabled(false);
    stage.render();
    model?.render(stage.renderer, stage.camera);
    const bytes = await shotPng(stage);
    const name = (pose.name ?? String(index)) + ".png";
    await shotPost(options, name, bytes);
    results.push({ index, name, bytes: bytes.length, width: stage.renderer.domElement.width,
      height: stage.renderer.domElement.height });
  }
  model?.dispose();
  return { poses: results.length, images: results };
}

// Three.js 只负责表现；角色数据来自 C++ 批量快照。
import * as THREE from './vendor/three.module.js';

const $ = id => document.getElementById(id);
const set = (id, value) => { $(id).textContent = value; };
const ms = n => n.toFixed(3) + ' ms';
const rowSize = 11;
let wasm, mesh, data = new Float32Array(), selected = 0, count = 0;
let renderer, camera, scene;
const dummy = new THREE.Object3D(), color = new THREE.Color();
function status(message, error = false) {
    set('status', message);
    $('status').classList.toggle('error', error);
}
function readBatch() {
    const start = performance.now();
    const pointer = wasm._demo_read();
    if (!pointer) throw new Error('C++ 批量读取失败');
    // 每次重新取得 HEAPF32，避免 WASM 内存增长导致旧视图失效。
    const snapshot = wasm.HEAPF32.slice(pointer / 4, pointer / 4 + count * rowSize);
    return { snapshot, elapsed: performance.now() - start };
}
function details() {
    if (!count) return;
    const i = selected * rowSize;
    const values = [
        ['角色 ID', data[i]], ['类型', data[i+1] ? '弓兵' : '步兵'],
        ['生命值', data[i+6] + ' / ' + data[i+7]], ['体力', data[i+8]],
        ['攻击', data[i+9]], ['状态', data[i+10] ? '存活' : '死亡'],
        ['位置 X / Z', data[i+2].toFixed(1) + ' / ' + data[i+4].toFixed(1)]
    ];
    $('details').replaceChildren(...values.flatMap(([key,value]) => {
        const dt = document.createElement('dt'), dd = document.createElement('dd');
        dt.textContent = key; dd.textContent = value;
        return [dt,dd];
    }));
}
function refresh() {
    const result = readBatch();
    data = result.snapshot;
    set('read_ms', ms(result.elapsed));
    set('bytes', (data.byteLength / 1024).toFixed(1) + ' KiB');
    const start = performance.now();
    let alive = 0;
    for (let i = 0; i < count; i++) {
        const k = i * rowSize, living = data[k+10] !== 0;
        alive += Number(living);
        dummy.position.set(data[k+2], data[k+3] + (living ? 0.7 : 0.15), data[k+4]);
        dummy.rotation.set(0, data[k+5], living ? 0 : Math.PI / 2);
        dummy.scale.set(1, living ? 1 : 0.4, 1);
        dummy.updateMatrix(); mesh.setMatrixAt(i, dummy.matrix);
        color.setHex(!living ? 0x718096 : i === selected ? 0x9be8a5 : data[k+1] ? 0xed9a59 : 0x5b9be5);
        mesh.setColorAt(i, color);
    }
    mesh.instanceMatrix.needsUpdate = true;
    mesh.instanceColor.needsUpdate = true;
    mesh.computeBoundingSphere();
    set('render_ms', ms(performance.now() - start));
    set('total', count); set('alive', alive); details();
}
function reset() {
    const requested = Number($('count').value);
    const start = performance.now();
    const result = wasm._demo_reset(requested);
    if (result !== requested) throw new Error('C++ 创建失败: ' + result);
    set('create_ms', ms(performance.now() - start));
    count = wasm._demo_count();
    selected = 0; $('selected').value = 1; $('selected').max = count;
    set('bench_ms', '—');
    if (mesh) { scene.remove(mesh); mesh.dispose(); mesh.geometry.dispose(); mesh.material.dispose(); }
    mesh = new THREE.InstancedMesh(new THREE.BoxGeometry(0.65,1.4,0.65), new THREE.MeshLambertMaterial(), count);
    mesh.instanceMatrix.setUsage(THREE.DynamicDrawUsage);
    scene.add(mesh);
    const extent = Math.ceil(Math.sqrt(count)) * 1.5;
    camera.position.set(extent * 0.7, extent * 1.05, extent * 0.8);
    camera.lookAt(0,0,0);
    camera.near = 0.1; camera.far = extent * 6; camera.updateProjectionMatrix();
    refresh(); status('C++ / WASM 已就绪；当前快照由一次批量读取获得。');
}
function operation(fn) {
    const result = fn();
    if (result !== 0) { status('C++ 拒绝操作，错误码 ' + result, true); return; }
    refresh(); status('操作成功，已重新读取 C++ 快照。');
}
function safe(fn) { return () => { try { fn(); } catch(e) { status(String(e), true); } }; }
async function init() {
    wasm = await window.createCharacterModule();
    if (wasm._demo_stride() !== rowSize) throw new Error('WASM 快照格式不匹配');
    scene = new THREE.Scene(); scene.background = new THREE.Color(0x111922);
    renderer = new THREE.WebGLRenderer({antialias:true});
    renderer.setPixelRatio(Math.min(devicePixelRatio,2));
    $('scene').appendChild(renderer.domElement);
    camera = new THREE.PerspectiveCamera(48,1,0.1,1000);
    scene.add(new THREE.HemisphereLight(0xe9f2ff,0x455568,2));
    const light = new THREE.DirectionalLight(0xffffff,2); light.position.set(10,20,10); scene.add(light);
    const grid = new THREE.GridHelper(160, 80, 0x405064, 0x273545); grid.position.y = -0.02; scene.add(grid);
    const resize = () => {
        const w = $('scene').clientWidth, h = $('scene').clientHeight;
        if (w && h) { renderer.setSize(w,h,false); camera.aspect = w/h; camera.updateProjectionMatrix(); }
    };
    new ResizeObserver(resize).observe($('scene')); resize();
    reset();
    $('reset').onclick = safe(reset);
    $('selected').onchange = safe(() => {
        const value = Number($('selected').value);
        if (!Number.isInteger(value) || value < 1 || value > count) { $('selected').value = selected + 1; return; }
        selected = value - 1; refresh();
    });
    $('damage').onclick = safe(() => operation(() => wasm._demo_health(selected,-25)));
    $('heal').onclick = safe(() => operation(() => wasm._demo_health(selected,25)));
    $('buff').onclick = safe(() => operation(() => wasm._demo_modifier(selected,1)));
    $('unbuff').onclick = safe(() => operation(() => wasm._demo_modifier(selected,0)));
    $('move').onclick = safe(() => operation(() => wasm._demo_move(selected,data[selected*rowSize+2]+1,data[selected*rowSize+4])));
    $('bench').onclick = safe(() => {
        const times = Array.from({length:30}, () => readBatch().elapsed).sort((a,b)=>a-b);
        set('bench_ms', ms(times[14]) + ' / ' + ms(times[28]));
        status('30 次完整批量读取，包含 C++ 快照生成及 JS TypedArray 复制，不包含渲染。');
    });
    renderer.domElement.addEventListener('click', e => {
        const rect = renderer.domElement.getBoundingClientRect();
        const ray = new THREE.Raycaster();
        ray.setFromCamera(new THREE.Vector2((e.clientX-rect.left)/rect.width*2-1, -(e.clientY-rect.top)/rect.height*2+1),camera);
        const hit = ray.intersectObject(mesh)[0];
        if (hit) { selected = hit.instanceId; $('selected').value = selected+1; refresh(); }
    });
    $('controls').disabled = false;
    let last = performance.now(), frames = 0;
    renderer.setAnimationLoop(() => {
        renderer.render(scene,camera);
        frames++;
        const now = performance.now();
        if (now-last >= 1000) { set('fps', (frames*1000/(now-last)).toFixed(1)); frames=0; last=now; }
    });
}
init().catch(e => status('初始化失败：' + e, true));

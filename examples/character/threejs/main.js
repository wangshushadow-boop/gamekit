// Three.js 只负责表现；角色数据来自 C++ 批量快照。
import * as THREE from './vendor/three.module.js';
import './character-client.js';

const $ = id => document.getElementById(id);
const set = (id, value) => { $(id).textContent = value; };
const ms = n => n.toFixed(3) + ' ms';
const rowSize = globalThis.CharacterClient.rowSize;
let positions = [];
let wasm, client, mesh, data = new DataView(new ArrayBuffer(0)), selected = 0, count = 0;
const f = (row, offset) => data.getFloat32(row * rowSize + offset, true);
const u = (row, offset) => data.getUint32(row * rowSize + offset, true);
const isArcher = row => row >= Math.ceil(count / 2);
let renderer, camera, scene;
const dummy = new THREE.Object3D(), color = new THREE.Color();
function status(message, error = false) {
    set('status', message);
    $('status').classList.toggle('error', error);
}
function readBatch() {
    const start = performance.now();
    const snapshot = client.read();
    return { snapshot, elapsed: performance.now() - start };
}
function details() {
    if (!count) return;
    const i = selected;
    const values = [
        ['角色 ID', data.getBigUint64(i*rowSize,true).toString()],
        ['类型', isArcher(i) ? '弓兵' : '步兵'],
        ['生命值', f(i,48) + ' / ' + f(i,28)], ['体力', f(i,52)],
        ['攻击', f(i,36)], ['状态', u(i,56) ? '存活' : '死亡'],
        ['位置 X / Z', positions[i].x.toFixed(1) + ' / ' + positions[i].z.toFixed(1)]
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
        if (u(i,60) !== 0) throw new Error('角色快照错误码 ' + u(i,60));
        const living = u(i,56) !== 0;
        alive += Number(living);
        dummy.position.set(positions[i].x, living ? 0.7 : 0.15, positions[i].z);
        dummy.rotation.set(0, 0, living ? 0 : Math.PI / 2);
        dummy.scale.set(1, living ? 1 : 0.4, 1);
        dummy.updateMatrix(); mesh.setMatrixAt(i, dummy.matrix);
        color.setHex(!living ? 0x718096 : i === selected ? 0x9be8a5 : isArcher(i) ? 0xed9a59 : 0x5b9be5);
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
    const next = new globalThis.CharacterClient(wasm);
    try { next.createScene(requested); }
    catch (e) { next.dispose(); throw e; }
    if (client) client.dispose();
    client = next;
    set('create_ms', ms(performance.now() - start));
    count = client.count;
    const columns = Math.ceil(Math.sqrt(count)), offset = (columns-1)*0.75;
    positions = Array.from({length:count},(_,i)=>({
        x:(i%columns)*1.5-offset, z:Math.floor(i/columns)*1.5-offset
    }));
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
    $('damage').onclick = safe(() => operation(() => client.health(selected,-25)));
    $('heal').onclick = safe(() => operation(() => client.health(selected,25)));
    $('buff').onclick = safe(() => operation(() => client.modifier(selected,true)));
    $('unbuff').onclick = safe(() => operation(() => client.modifier(selected,false)));
    $('move').onclick = safe(() => {
        if (!u(selected,56)) return status('已死亡的角色不能移动',true);
        positions[selected].x += 1;
        refresh(); status('已更新场景位置。');
    });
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

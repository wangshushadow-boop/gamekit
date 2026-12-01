import {dot} from './sphere.js';

const key='nautilus.island.v1';
const direction=v=>Array.isArray(v) && v.length===3 && v.every(Number.isFinite) && Math.abs(Math.hypot(...v)-1)<.001;
const count=n=>Number.isSafeInteger(n) && n>=0;

// v1 存档格式不变；保存值快照，不序列化 Context 或 BigInt 实例 ID。
export function save(island) {
    const {player,berries,friendship,bushes}=island;
    localStorage.setItem(key,JSON.stringify({version:1,player:{p:player.p,f:player.f,hp:island.playerHealth},berries,friendship,bushes}));
}
export function restore(island) {
    const raw=localStorage.getItem(key);
    if(!raw)return;
    const s=JSON.parse(raw),current=island.kit.snapshot(island.player.id);
    if(s.version!==1 || !count(s.berries) || s.berries>0xffffffff || !count(s.friendship) ||
        !direction(s.player?.p) || !direction(s.player.f) || Math.abs(dot(s.player.p,s.player.f))>.001 ||
        !Number.isFinite(s.player.hp) || s.player.hp<=0 || s.player.hp>current.max_health ||
        current.hp+Math.fround(s.player.hp-current.hp)<=0 ||
        !Array.isArray(s.bushes) || !s.bushes.length ||
        !s.bushes.every(b=>direction(b.p) && Number.isFinite(b.ready) && b.ready>=0 && b.ready<=island.config.regrow))
        throw new Error('无法读取这份存档');
    // 一次批量 add 由 Inventory 校验容量；失败不改变物品状态。
    if(s.berries&&!island.kit.addBerry(s.berries))throw new Error('存档浆果超出背包容量');
    island.kit.health(island.player.id,s.player.hp-current.hp);
    Object.assign(island.player,{p:s.player.p,f:s.player.f});
    Object.assign(island,{friendship:s.friendship,bushes:s.bushes});
}

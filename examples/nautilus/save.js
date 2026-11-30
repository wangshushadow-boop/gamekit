import {dot} from './sphere.js';

const key='nautilus.island.v1';
const direction=v=>Array.isArray(v) && v.length===3 && v.every(Number.isFinite) && Math.abs(Math.hypot(...v)-1)<.001;
const count=n=>Number.isSafeInteger(n) && n>=0;

// 只保存长期状态；重进游戏后动物回到栖息地，不延续半途的冲撞。
export function save(island) {
    const {player,berries,friendship,bushes}=island;
    localStorage.setItem(key,JSON.stringify({version:1,player,berries,friendship,bushes}));
}

export function restore(island) {
    const raw=localStorage.getItem(key);
    if(!raw)return;
    const s=JSON.parse(raw);
    if(s.version!==1 || !count(s.berries) || !count(s.friendship) ||
        !direction(s.player?.p) || !direction(s.player.f) || Math.abs(dot(s.player.p,s.player.f))>.001 ||
        !Number.isFinite(s.player.hp) || s.player.hp<=0 || s.player.hp>island.config.player_health ||
        !Array.isArray(s.bushes) || !s.bushes.length ||
        !s.bushes.every(b=>direction(b.p) && Number.isFinite(b.ready) && b.ready>=0 && b.ready<=island.config.regrow))
        throw new Error('无法读取这份存档');
    Object.assign(island,{player:s.player,berries:s.berries,friendship:s.friendship,bushes:s.bushes});
}


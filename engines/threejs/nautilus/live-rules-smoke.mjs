import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {readLiveRules} from './live-rules.mjs';

const read=path=>readFileSync(new URL(path,import.meta.url),'utf8');
const hex=text=>Buffer.from(text).toString('hex');
const input=read('../../../games/nautilus/config/input.yaml');
const presentation=read('../../../games/nautilus/config/presentation.yaml');
const camera=read('config/camera.yaml');
const full={'config/input.yaml':hex(input),'config/presentation.yaml':hex(presentation),
    'threejs/camera.yaml':hex(camera),'config/world.yaml':'ignored','input_defaults.yaml':'ignored'};
const update=(rules_revision,live_rules,previous)=>readLiveRules({rules_revision,live_rules},previous);
const storage=new Map();
globalThis.localStorage={getItem:key=>storage.get(key),setItem:(key,value)=>storage.set(key,value),removeItem:key=>storage.delete(key)};

const first=update(1,full);
assert.equal(first.bindings.labels.walk_forward,'前进');
assert.equal(first.bindings.action('KeyW'),'walk_forward');
assert.equal(readLiveRules({},first),first);
const moved={'config/input.yaml':hex(input.replace('"KeyW"','"KeyJ"'))};
const second=update(2,moved,first);
assert.equal(second.bindings.action('KeyJ'),'walk_forward');
assert.equal(second.camera,first.camera);
assert.equal(second.presentation,first.presentation);
const zoom={'threejs/camera.yaml':hex(camera.replace('"damping": 9','"damping": 12'))};
const visual={'config/presentation.yaml':hex(presentation.replace('"height_m": 3.1','"height_m": 3.7'))};
const third=update(4,{...zoom,...visual},second);
assert.equal(third.bindings,second.bindings);
assert.equal(third.camera.camera.damping,12);
assert.equal(third.presentation.assets.bindings.tree.height_m,3.7);
assert.equal(update(2,moved,third),third);
assert.deepEqual(update(4,{...full,...moved,...zoom,...visual}),third);

// 玩家保存的是整套个人布局，恢复默认后继续跟随房主。
third.bindings.save({...third.bindings.current,jump:['KeyY']});
const personal=update(5,full,third);
assert.equal(personal.bindings.action('KeyY'),'jump');
assert.deepEqual(personal.bindings.defaults.walk_forward,['KeyW','ArrowUp']);
personal.bindings.save(personal.bindings.defaults);
assert.equal(update(6,moved,personal).bindings.action('KeyJ'),'walk_forward');
assert.equal(update(1,full).bindings.action('KeyW'),'walk_forward');

assert.throws(()=>update(1,moved));
for(const invalid of ['1','zz','ff',hex('{}'),hex(input.replace('"KeyW"','"Space"'))]){
    assert.throws(()=>update(5,{'config/input.yaml':invalid},third));
}
assert.throws(()=>update(5,{...moved,'threejs/camera.yaml':hex('{}')},third));
assert.throws(()=>update(5,{'config/presentation.yaml':hex(presentation.replace('"height_m": 3.1','"height_m": -1'))},third));
assert.equal(third.camera.camera.damping,12);
assert.equal(third.presentation.assets.bindings.tree.height_m,3.7);
console.log('Nautilus initial, late join, incremental and invalid client rules passed');

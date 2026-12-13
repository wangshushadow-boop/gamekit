import test from 'node:test';
import assert from 'node:assert/strict';
import { debugCommand, destinationOptions, worldChange } from './debug.mjs';

test('目标从可达目录选取，自动分线、指定实例和场内坐标互斥', () => {
  const options = destinationOptions([
    { planet: 5, instance: 0, kind: 0 },
    { planet: 0, instance: 27, kind: 3 },
  ]);
  assert.match(options[0].name, /星球 5/);
  assert.match(options[1].name, /副本/);
  const go = destination => debugCommand(8, 'teleport', { destination });
  assert.deepEqual(go(options[0].id), { player: 8, action: 'teleport', planet: 5 });
  assert.deepEqual(go(options[1].id), { player: 8, action: 'teleport', instance: 27 });
  assert.deepEqual(debugCommand(8, 'teleport', { x: '0', y: '1.5', z: '-8' }),
    { player: 8, action: 'teleport', x: 0, y: 1.5, z: -8 });
});

test('命令保留物品 ID 与布尔值，数值按接口单位转换，拒绝精度丢失', () => {
  assert.deepEqual(debugCommand(3, 'give', { definition: '001', count: '4' }),
    { player: 3, action: 'give', definition: '001', count: 4 });
  assert.deepEqual(debugCommand(3, 'build', { kind: '4', rotation: '90' }),
    { player: 3, action: 'build', kind: 4, rotation: Math.PI / 2 });
  assert.deepEqual(debugCommand(3, 'production', { building: 4, start: true }),
    { player: 3, action: 'production', building: 4, start: true });
  assert.throws(() => debugCommand(3, 'gold', { count: '9007199254740993' }));
  assert.throws(() => debugCommand(undefined, 'gold', { count: '1' }));
});

test('切换世界时带上已确认的世界编号，种子与快照编号不转成浮点数', () => {
  const seed = '18446744073709551615';
  assert.deepEqual(worldChange(null, { seed }), { action: 'create', confirm: true, expected: '', seed });
  const current = { world_id: 'world' };
  const snapshot = '20261213T000000Z-123456789012';
  assert.deepEqual(worldChange(current, { snapshot }),
    { action: 'restore', confirm: true, expected: 'world', snapshot });
});

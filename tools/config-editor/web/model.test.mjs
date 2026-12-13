import test from 'node:test';
import assert from 'node:assert/strict';
import { Journal, changes, commonSections, diff, matches, sections, status } from './model.mjs';

test('常用调参隐藏版本、内部标识、抽象模板及数组操作，保留继承数值', () => {
  const fields = [
    { path: 'schema_version', type: 'number', value: 1 },
    { path: 'definitions', type: 'array', value: [{ id: 'base', abstract: true }, { id: 'rabbit', name: '绒耳兔' }] },
    { path: 'definitions[0].hp', type: 'number', value: 10 },
    { path: 'definitions[1].id', type: 'number', value: 2 },
    { path: 'definitions[1].attributes.max_health', label: '生命上限，点', inherited: 'base', type: 'number', value: 10 },
  ];
  const groups = commonSections(fields, '绒耳兔');
  assert.equal(groups.length, 1);
  assert.equal(groups[0].title, '绒耳兔');
  assert.deepEqual(groups[0].fields, [fields[4]]);
  assert.deepEqual(commonSections(fields, '').flatMap(g => g.fields), [fields[4]]);
});

test('快捷区按玩法收敛，全字段仍可搜索其余配置', () => {
  const fields = [
    { path: 'movement.sprint_speed', label: '前进冲刺速度，单位米/秒，非负', type: 'number', value: 10 },
    { path: 'physics.tree_radius_m', label: '树干碰撞半径', type: 'number', value: 2 },
  ];
  assert.deepEqual(commonSections(fields, '冲刺', 'config/motion.yaml')[0].fields, [fields[0]]);
  assert.equal(commonSections(fields, '树干', 'config/motion.yaml').length, 0);
  assert.equal(sections(fields, '树干').length, 1);
});

test('中文确认预览显示数值与开关变化，结构调整改用完整差异', () => {
  const old = [{ path: 'movement.sprint_speed', label: '前进冲刺速度，单位米/秒', type: 'number', value: 10 },
    { path: 'light.enabled', label: '是否启用灯光', type: 'boolean', value: false }];
  const next = [{ ...old[0], value: 12 }, { ...old[1], value: true }];
  assert.deepEqual(changes(old, next).map(c => [c.title, c.from, c.to]),
    [['冲刺速度', '10 米/秒', '12 米/秒'], ['是否启用灯光', '关闭', '开启']]);
  assert.deepEqual(changes(old, next.slice(1)), []);
});

test('草稿、会话、项目独立，应用不等于保存', () => {
  assert.deepEqual(status({ source: 'a', saved: 'a', live: null }), { draft: false, session: null, disk: true });
  assert.deepEqual(status({ source: 'b', saved: 'a', live: 'b' }), { draft: false, session: true, disk: false });
  assert.deepEqual(status({ source: 'b', saved: 'a', live: 'c' }), { draft: true, session: false, disk: false });
});

test('撤销后编辑会截断重做，连续源码输入合为一步', () => {
  const history = new Journal('a');
  history.record('b', '字段');
  history.record('c', '源码', true);
  history.record('cd', '源码', true);
  assert.equal(history.entries.length, 3);
  history.go(1);
  assert.equal(history.source, 'b');
  history.record('d', '重置');
  assert.equal(history.entries[2].source, 'd');
  assert.throws(() => history.go(3));
});

test('全局检索包含中文注释、路径、大小写不敏感的值', () => {
  assert.equal(matches('生命 Beast', 'name: beast # 生命上限'), true);
  assert.equal(matches('movement.sprint', 'movement.sprint_speed'), true);
  assert.equal(matches('其它', 'name: beast'), false);
});

test('模板按数组下标分组，按模板名和继承来源可搜索', () => {
  const fields = [
    { path: 'definitions', type: 'array', value: [{ id: 'a' }, { id: 'b', name: '兔子' }] },
    { path: 'definitions[0].id', value: 'a' },
    { path: 'definitions[1].id', value: 'b' },
    { path: 'definitions[1].attributes.hp', inherited: 'base', value: 3 },
  ];
  assert.equal(sections(fields, '').length, 3);
  assert.equal(sections(fields, '兔子')[0].fields.length, 2);
  assert.equal(sections(fields, 'base')[0].path, 'definitions[1]');
});

test('行差异区分删除与新增，保留行号和末尾换行差异', () => {
  assert.deepEqual(diff('a\nb\nc', 'a\nB\nc').map(r => [r.old, r.next, r.line]),
    [[1, 1, 'a'], [2, null, 'b'], [null, 2, 'B'], [3, 3, 'c']]);
  assert.deepEqual(diff('a', 'a'), []);
  assert.equal(diff('a', 'a\n').at(-1).next, 2);
  assert.equal(diff('a\n'.repeat(1500), 'b\n'.repeat(1500)).length, 3001);
});

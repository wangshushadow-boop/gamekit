import { caption, changes, commonSections, diff, Journal, matches, sections, status } from './model.mjs';
import { setupDebug } from './debug.mjs';

const $ = id => document.getElementById(id);
const token = new URLSearchParams(location.hash.slice(1)).get('token');
if (location.hash) history.replaceState(null, '', location.pathname + location.search);
if (token) sessionStorage.setItem('token', token);
let catalog, file, debug, view = 'fields';
const drafts = new Map();
const shortcuts = [
  'config/motion.yaml', 'config/definitions/actors/monsters.yaml',
  'config/definitions/actors/bosses.yaml', 'config/world.yaml', 'threejs/camera.yaml',
];
const formView = name => name === 'fields' || name === 'common';

function element(tag, text, className) {
  const el = document.createElement(tag);
  if (text != null) el.textContent = text;
  if (className) el.className = className;
  return el;
}

function button(label, task, className) {
  const el = element('button', label, className);
  el.onclick = () => run(task);
  return el;
}

function notice(message, error = false) {
  $('notice').classList.toggle('error', error);
  $('notice').textContent = message;
}

async function request(action, body, key = sessionStorage.getItem('token')) {
  const response = await fetch('/api/' + action, {
    method: 'POST', headers: { 'Content-Type': 'application/json', Authorization: 'Bearer ' + key },
    body: JSON.stringify(body),
  });
  const result = await response.json();
  if (!response.ok) {
    if (response.status === 401 || response.status === 403) showLogin();
    const advice = response.status === 409 && ['validate', 'apply', 'save'].includes(action)
      ? ' 草稿已保留。请刷新并对比最新版本。' : '';
    throw new Error((result.error || '请求失败') + advice);
  }
  return result;
}

// 输入框失焦提交的修改必须先于随后点击的校验、切换或保存执行。
let queue = Promise.resolve();
function run(task) {
  queue = queue.then(async () => {
    document.body.classList.add('busy');
    // 调试操作直接影响共用存档，等待回执期间锁定玩家和提交按钮。
    $('debug').inert = $('debug-tools').inert = true;
    try {
      await task();
    } catch (err) {
      const message = err instanceof TypeError ? '无法完成请求，请检查配置服务。' + err.message : err.message;
      if ($('login').open) $('auth-error').textContent = message;
      notice(message, true);
    } finally {
      $('debug').inert = $('debug-tools').inert = false;
      document.body.classList.remove('busy');
    }
  });
}

function drawDiff(container, before, after) {
  const rows = diff(before, after);
  const block = element('div', '', 'changes');
  if (!rows.length) block.append(element('p', '两个版本内容一致。', 'empty'));
  let gap = false;
  for (const [i, row] of rows.entries()) {
    const op = !row.old ? '+' : !row.next ? '−' : ' ';
    if (op === ' ' && rows.slice(Math.max(0, i - 3), i + 4).every(r => r.old && r.next)) {
      if (!gap) block.append(element('div', '···', 'gap'));
      gap = true;
      continue;
    }
    gap = false;
    const line = element('div', '', !row.old ? 'added' : !row.next ? 'removed' : '');
    line.append(element('span', row.old), element('span', row.next), element('b', op),
      element('code', row.line.replace(/\r$/, '␍')));
    block.append(line);
  }
  container.replaceChildren(block);
}

function confirmChange(title, description, before, after, summary = []) {
  $('question').textContent = title;
  $('explain').textContent = description;
  $('preview').replaceChildren();
  if (summary.length) {
    for (const change of summary) {
      const row = element('div', '', 'change');
      row.append(element('strong', change.title), element('span', change.from), element('span', '→'),
        element('b', change.to), element('span', change.timing, 'tag'));
      $('preview').append(row);
    }
    const details = element('details');
    const block = element('div');
    details.append(element('summary', '查看完整源码差异'), block);
    drawDiff(block, before, after);
    $('preview').append(details);
  } else if (before != null) drawDiff($('preview'), before, after);
  const dialog = $('confirm');
  dialog.returnValue = '';
  dialog.showModal();
  return new Promise(resolve => dialog.onclose = () => resolve(dialog.returnValue === 'accept'));
}

function directory() {
  const groups = new Map();
  const query = $('search').value;
  const closed = new Set(Array.from($('files').querySelectorAll('details:not([open])'), el => el.dataset.group));
  $('files').replaceChildren();
  let count = 0;
  const favorites = query ? [] : shortcuts.map(path => catalog.files.find(m => m.path === path)).filter(Boolean);
  for (const meta of [...favorites, ...catalog.files.filter(m => !favorites.includes(m))]) {
    const category = favorites.includes(meta) ? '常用入口' : meta.group;
    const doc = drafts.get(meta.path);
    const source = doc?.source ?? meta.source;
    const fields = doc?.fields.map(f => f.path + ' ' + f.comment + ' ' + f.label).join(' ');
    if (!matches(query, meta.path, meta.title, meta.group, source, fields)) continue;
    count++;
    if (!groups.has(category)) {
      const group = element('details');
      group.open = !!query || !closed.has(category);
      group.dataset.group = category;
      group.append(element('summary', category));
      groups.set(category, group);
      $('files').append(group);
    }
    const link = button(meta.title, () => openFile(meta), 'file');
    link.title = meta.path;
    if (file?.path === meta.path) link.setAttribute('aria-current', 'true');
    if (doc && !status(doc).disk) link.append(element('span', '●'));
    groups.get(category).append(link);
  }
  $('count').textContent = count + ' / ' + catalog.files.length;
  if (!count) $('files').append(element('p', '没有匹配的配置', 'empty'));
}

function indicators() {
  const { session, disk } = status(file);
  $('session').textContent = session == null ? '离线编辑' : session ? '已同步会话' : '未应用到会话';
  $('disk').textContent = disk ? '与项目一致' : '未保存到项目';
  $('session').classList.toggle('different', session === false);
  $('disk').classList.toggle('different', !disk);
  $('undo').disabled = !file.journal.index;
  $('redo').disabled = file.journal.index + 1 >= file.journal.entries.length;
  $('apply').disabled = !catalog.online || session !== false;
  $('save').disabled = !catalog.writable || disk;
  $('save').title = catalog.writable ? '预览差异并写入项目文件' : '服务未开启项目写入权限';
  $('apply').title = session == null ? '此文件未连接在线会话' : '仅更新运行中的会话';
  $('guide').textContent = [
    '拖动滑条或直接输入数值，修改会先留在草稿中。',
    session == null ? '离线时无法应用到会话。' : '想在游戏中试用，选「应用到会话」。',
    catalog.writable ? '想保留到项目文件，选「保存到项目」。' : '当前未开启项目写入。',
  ].join('');
  $('reset').disabled = file.source === file.baseline;
  $('base').options[1].disabled = session == null;
  if (session == null && $('base').value === 'live') $('base').value = 'saved';
}

async function openFile(meta) {
  const previous = drafts.get(meta.path);
  // 别的文件可能刚改过父模板。重新打开时刷新未编辑的页面，已有草稿仍须手动合并。
  if (!previous || (previous.source === previous.opened && !status(previous).draft)) {
    const data = await request('read', { path: meta.path });
    const journal = previous?.journal ?? new Journal(data.source);
    if (journal.source !== data.source) journal.record(data.source, '读取最新版本');
    drafts.set(meta.path, { ...meta, ...data, opened: data.source, journal, folded: previous?.folded ?? new Set() });
  }
  file = drafts.get(meta.path);
  $('workspace').hidden = false;
  $('refresh').disabled = $('validate').disabled = false;
  $('sidebar').classList.remove('open');
  $('title').textContent = meta.title;
  $('group').textContent = meta.group;
  $('path').textContent = meta.path;
  $('timing').textContent = meta.timing;
  const query = $('search').value;
  $('filter').value = query && sections(file.fields, query).length ? query : '';
  $('content').scrollTop = 0;
  const simple = commonSections(file.fields, $('filter').value, file.path).length > 0;
  render(file.unparsed ? 'raw' : simple ? 'common' : 'fields');
  notice(simple ? '需要更多参数时，切换到「完整字段」。' : '应用和保存前会显示变更预览。');
}

async function refresh() {
  const data = await request('read', { path: file.path });
  const keep = file.source !== data.source && (status(file).draft || file.source !== file.opened);
  if (keep && !await confirmChange('对比最新版本', '左侧行号为最新内容，右侧为当前草稿。确认后保留草稿，后续提交将基于最新版本。', data.source, file.source)) return;
  const { source } = file;
  Object.assign(file, data, { opened: data.source });
  if (keep) {
    file.source = source;
    file.unparsed = true;
    render('diff');
  } else {
    file.journal.record(data.source, '刷新文件');
    file.unparsed = false;
    render(view === 'common' ? 'common' : 'fields');
  }
  notice(keep ? '已刷新版本，保留了草稿。可切换对比版本或使用最新内容。' : '已获取最新版本。');
}

async function submit(action) {
  const { path, source, revision, saved, live } = file;
  if (action !== 'validate') {
    const save = action === 'save';
    const before = save ? saved : live;
    let summary = [];
    if (view === 'common') {
      const previous = await request('inspect', { path, source: before });
      summary = changes(previous.fields, file.fields);
    }
    const message = save ? '将写入 ' + path + '。当前会话保持不变。'
      : '更新运行中的会话，项目文件保持不变。具体生效时间见各项说明。';
    if (!await confirmChange(save ? '保存到项目' : '应用到会话', message, before, source, summary)) return;
  }
  const response = await request(action, { path, source, revision });
  Object.assign(file, response, { unparsed: false });
  if (action === 'apply' || (action === 'save' && !catalog.online)) file.opened = file.source;
  file.journal.record(file.source, '服务返回版本');
  render(view);
  notice({ apply: '已应用到会话，未写入项目。', save: '已保存到项目，未更新会话。', validate: '校验通过，未应用或保存。' }[action]);
}

async function edit(path, op, value) {
  if (op === 'remove' && !await confirmChange('删除数组项', '从草稿移除 ' + path + '。可在历史中撤销。')) return;
  const previous = file.source;
  let result;
  try {
    result = await request('inspect', { path: file.path, source: previous, edit: { path, op, value } });
  } catch (error) {
    // 编辑失败不能把输入框中未被接受的值当成已提交的草稿。
    render(view);
    throw error;
  }
  const original = file.fields.find(f => f.path === path);
  const name = view === 'common' && original ? caption(original).title : path;
  const label = { set: '修改', reset: '重置', add: '添加', remove: '移除' }[op] + ' ' + name;
  file.journal.record(result.source, label);
  Object.assign(file, result);
  if (op === 'add') {
    $('filter').value = '';
    file.folded.clear();
  }
  if (op === 'set' && $('content').contains(document.activeElement)) {
    // 滑条松开后焦点仍在控件上，单独刷新继承标记与恢复按钮，避免中断连续输入。
    const updated = file.fields.find(f => f.path === path);
    if (updated && (updated.inherited !== original?.inherited || updated.overridden !== original?.overridden)) {
      const row = Array.from($('content').querySelectorAll('.row')).find(el => el.dataset.path === path);
      if (row) {
        const fresh = fieldRow(updated);
        row.querySelector('.detail').replaceWith(fresh.querySelector('.detail'));
        row.querySelector('.tools').replaceWith(fresh.querySelector('.tools'));
      }
    }
    directory();
    indicators();
  } else render(view);
  if (op === 'add') {
    const last = result.fields.find(f => f.path === path).value.length - 1;
    const target = path + '[' + last + ']';
    const row = Array.from($('content').querySelectorAll('.row')).find(el =>
      el.dataset.path === target || el.dataset.path.startsWith(target + '.'));
    row?.scrollIntoView({ block: 'center' });
  }
  notice('草稿已' + label + (op === 'add' ? '。请检查新增项的标识和引用。' : '。可撤销，应用或保存前会显示预览。'));
}

function scalar(field) {
  const { path, type, value, options } = field;
  const controls = element('div', '', 'controls');
  if (path.split('.').at(-1) === 'schema_version') {
    controls.append(element('code', value));
    return controls;
  }
  const input = element(options?.length ? 'select' : 'input');
  input.setAttribute('aria-label', path);
  const update = next => run(() => edit(path, 'set', next));
  if (options?.length) {
    const choices = options.includes(value) ? options : [value, ...options];
    for (const option of choices) input.append(new Option(String(option), '', false, option === value));
    input.onchange = () => update(choices[input.selectedIndex]);
  } else if (type === 'boolean') {
    input.type = 'checkbox';
    input.checked = value;
    input.setAttribute('role', 'switch');
    const state = element('span', value ? '开启' : '关闭');
    controls.append(state);
    input.onchange = () => {
      state.textContent = input.checked ? '开启' : '关闭';
      update(input.checked);
    };
  } else if (type === 'number') {
    input.type = 'number';
    input.step = 'any';
    input.value = value;
    input.required = true;
    const slider = element('input');
    slider.type = 'range';
    slider.setAttribute('aria-label', path + ' 滑条');
    slider.title = '快捷调节范围，精确数值可直接输入';
    const magnitude = Math.abs(value) || 1;
    slider.min = value < 0 ? -2 * magnitude : 0;
    slider.max = 2 * magnitude;
    slider.step = magnitude / 100;
    slider.value = value;
    slider.oninput = () => input.value = Number(Number(slider.value).toPrecision(12));
    slider.onchange = () => update(input.valueAsNumber);
    input.onchange = () => {
      if (!input.reportValidity()) {
        input.value = value;
        return;
      }
      update(input.valueAsNumber);
    };
    if (Number.isInteger(value) && !Number.isSafeInteger(value)) {
      input.disabled = slider.disabled = true;
      input.title = '超出浏览器精确整数范围，请在源码中修改';
    }
    controls.append(slider);
  } else {
    input.value = value ?? '';
    input.placeholder = type === 'null' ? '空值' : '';
    input.onchange = () => update(input.value);
  }
  input.onkeydown = e => { if (e.key === 'Enter') input.blur(); };
  controls.append(input);
  const { unit } = caption(field);
  if (view === 'common' && type === 'number' && unit) controls.append(element('span', unit, 'unit'));
  return controls;
}

function addItem(field) {
  if (field.value.length) return edit(field.path, 'add');
  const raw = window.prompt('空数组需要首项。输入 JSON 值，例如 "new_id"、1 或 {"id":"new_id"}。');
  if (raw == null) return;
  let value;
  try { value = JSON.parse(raw); }
  catch { throw new Error('数组首项不是有效的 JSON。字符串需用英文双引号。'); }
  return edit(field.path, 'add', value);
}

function fieldRow(field) {
  const row = element('div', '', 'row');
  const { path, label, comment, type, inherited, overridden, timing } = field;
  row.dataset.path = path;
  const detail = element('div', '', 'detail');
  const simple = view === 'common';
  const { title, help } = caption(field);
  detail.append(element('strong', simple ? title : label || path.split('.').at(-1)));
  if (timing && (!simple || timing !== file.timing)) detail.append(element('span', timing, 'tag'));
  if (!simple) detail.append(element('code', path));
  const hint = simple ? help : comment;
  if (hint && (simple || hint !== label)) detail.append(element('p', hint));
  if (inherited != null) detail.append(element('span', simple ? '跟随模板，修改仅影响当前对象及其子模板'
    : '继承自 ' + inherited + ' · 编辑后覆盖', 'inherit'));
  if (overridden != null) detail.append(element('span', simple ? '已单独设置' : '已覆盖 ' + overridden, 'override'));
  row.append(detail);
  if (type === 'array') {
    const add = button('＋ 添加一项', () => addItem(field), 'accent');
    add.title = field.value.length ? '复制末项到数组末尾' : '输入首项';
    const tools = element('div', '', 'controls');
    tools.append(element('span', field.value.length + ' 项'), add);
    row.append(tools);
  } else row.append(scalar(field));
  const actions = element('div', '', 'tools');
  if (!simple && /\[\d+\]$/.test(path)) actions.append(button('删除', () => edit(path, 'remove'), 'danger'));
  const reset = button(overridden != null ? '恢复继承' : '重置', () => edit(path, 'reset'));
  reset.title = overridden != null ? '删除本地覆盖，继续跟随父模板' : '恢复初始值';
  reset.disabled = inherited != null || path.split('.').at(-1) === 'schema_version';
  actions.append(reset);
  row.append(actions);
  return row;
}

function drawFields() {
  const query = $('filter').value;
  const simple = view === 'common';
  const groups = simple ? commonSections(file.fields, query, file.path) : sections(file.fields, query);
  $('total').textContent = groups.reduce((n, s) => n + s.fields.length, 0) + ' 项';
  const fragment = document.createDocumentFragment();
  for (const group of groups) {
    const box = element('details', '', 'section');
    box.open = !!query || !file.folded.has(group.path);
    box.ontoggle = () => {
      if (!box.isConnected || query) return;
      if (box.open) file.folded.delete(group.path);
      else file.folded.add(group.path);
    };
    const head = element('summary');
    head.append(element('strong', group.title));
    if (!simple) {
      if (group.title !== group.path) head.append(element('code', group.path));
      if (group.item?.abstract) head.append(element('span', '抽象模板', 'tag'));
      if (group.item?.extends != null) head.append(element('span', '继承自 ' + group.item.extends, 'inherit'));
      if (group.item) head.append(button('删除此项', () => edit(group.path, 'remove'), 'danger'));
    }
    box.append(head, ...group.fields.map(fieldRow));
    fragment.append(box);
  }
  if (!groups.length) {
    const empty = element('div', simple ? '常用调参中没有匹配项。' : '没有匹配的字段，请调整筛选词。', 'empty');
    if (simple) empty.append(button(query ? '在完整字段中查找' : '打开完整字段', () => switchView('fields'), 'accent'));
    fragment.append(empty);
  }
  $('content').replaceChildren(fragment);
}

function render(nextView) {
  if (view !== nextView) $('content').scrollTop = 0;
  view = nextView;
  file.journal.typing = false;
  directory();
  indicators();
  for (const tab of $('views').children) tab.setAttribute('aria-pressed', tab.dataset.view === view);
  $('raw').hidden = view !== 'raw';
  $('filters').hidden = !formView(view);
  $('guide').hidden = view !== 'common';
  $('path').hidden = view === 'common';
  $('workspace').classList.toggle('simple', view === 'common');
  $('filter').placeholder = view === 'common' ? '查找常用参数' : '筛选全部字段或模板';
  $('compare').hidden = view !== 'diff';
  const content = $('content');
  content.hidden = view === 'raw';
  if (formView(view)) drawFields();
  if (view === 'raw') $('raw').value = file.source;
  if (view === 'diff') drawDiff(content, file[$('base').value], file.source);
  if (view === 'history') {
    content.replaceChildren(element('p', '本页保留最近 50 个版本。选择记录仅回退草稿，不会改写项目文件或会话。', 'hint'));
    file.journal.entries.forEach(({ label, time }, i) => {
      const entry = button(label, () => go(i), 'record');
      entry.disabled = file.journal.index === i;
      entry.append(element('span', entry.disabled ? '当前版本' : time));
      content.append(entry);
    });
  }
}

async function switchView(nextView) {
  if (formView(nextView) && file.unparsed) {
    const { path, source } = file;
    try {
      const result = await request('inspect', { path, source });
      if (source !== file.source) return;
      file.fields = result.fields;
      file.unparsed = false;
      notice('已解析草稿。应用或保存前可进一步校验。');
    } catch (error) {
      render('raw');
      throw error;
    }
  }
  render(nextView);
}

function go(index) {
  file.journal.go(index);
  file.source = file.journal.source;
  file.unparsed = true;
  notice('已切换草稿版本。');
  return switchView(view);
}

function replaceSource(source, label) {
  file.journal.record(source, label);
  return go(file.journal.index);
}

function showLogin() {
  $('auth-error').textContent = '';
  $('token').value = '';
  $('login').showModal();
}

async function connect(key) {
  if (!key) {
    notice('请使用启动终端提供的令牌连接。');
    showLogin();
    return;
  }
  catalog = await request('catalog', {}, key);
  sessionStorage.setItem('token', key);
  $('login').close();
  $('token').value = '';
  $('online').textContent = catalog.online ? '会话在线' : '离线编辑';
  $('online').classList.toggle('connected', catalog.online);
  $('modes').hidden = !catalog.dev;
  $('group').hidden = catalog.dev;
  debug = catalog.dev && setupDebug(catalog, { request, run, notice, confirmChange, element, button });
  await showMode(catalog.dev);
}

async function showMode(debugging) {
  $('sidebar').classList.remove('open');
  document.body.classList.toggle('debugging', debugging);
  document.title = document.querySelector('.brand small').textContent = debugging ? '螺屿 · 游戏调试' : '螺屿 · 配置管理';
  $('show-debug').setAttribute('aria-pressed', debugging);
  $('show-config').setAttribute('aria-pressed', !debugging);
  $('config-tools').hidden = debugging;
  $('workspace').hidden = debugging || !file;
  $('debug').hidden = $('debug-menu').hidden = $('debug-tools').hidden = !debugging;
  if (debugging) return debug();
  if (file) {
    notice('已保留当前配置草稿。');
    return;
  }
  directory();
  const meta = catalog.files.find(m => m.path === shortcuts[0]) ?? catalog.files[0];
  if (meta) await openFile(meta);
  else notice('没有找到可编辑的配置文件。', true);
}

$('show-debug').onclick = () => run(() => showMode(true));
$('show-config').onclick = () => run(() => showMode(false));
$('connect').onclick = showLogin;
$('cancel').onclick = () => $('login').close();
$('auth').onsubmit = event => {
  event.preventDefault();
  run(() => connect($('token').value.trim()));
};
$('menu').onclick = () => $('sidebar').classList.add('open');
$('close-menu').onclick = () => $('sidebar').classList.remove('open');
$('search').oninput = () => { if (catalog) directory(); };
$('filter').oninput = () => { drawFields(); $('content').scrollTop = 0; };
$('base').onchange = () => render('diff');
$('expand').onclick = $('collapse').onclick = e => {
  for (const group of $('content').children) group.open = e.target.id === 'expand';
};
$('views').onclick = e => {
  if (e.target.dataset.view) run(() => switchView(e.target.dataset.view));
};
$('undo').onclick = () => run(() => go(file.journal.index - 1));
$('redo').onclick = () => run(() => go(file.journal.index + 1));
$('restore').onclick = () => run(() => replaceSource(file[$('base').value], '使用对比版本'));
$('reset').onclick = () => run(async () => {
  if (await confirmChange('重置文件', '将草稿恢复至配置服务首次读取的版本。', file.source, file.baseline)) {
    await replaceSource(file.baseline, '重置文件');
  }
});
$('refresh').onclick = () => run(refresh);
for (const action of ['apply', 'save', 'validate']) {
  $(action).onclick = () => run(() => submit(action));
}
$('raw').oninput = () => {
  const text = $('raw').value;
  file.source = file.source.includes('\r\n') ? text.replaceAll('\n', '\r\n') : text;
  file.unparsed = true;
  file.journal.record(file.source, '编辑源码', true);
  indicators();
  directory();
  notice('源码编辑中。切换到字段视图时会重新解析。');
};
$('raw').onblur = () => { file.journal.typing = false; };
$('content').oninput = () => {
  $('apply').disabled = !catalog.online || file.live == null;
  $('save').disabled = !catalog.writable;
  $('undo').disabled = $('reset').disabled = false;
};
document.addEventListener('keydown', event => {
  if (event.key === 'Escape') $('sidebar').classList.remove('open');
  if ($('debug').hidden && (event.ctrlKey || event.metaKey) && event.key.toLowerCase() === 'k' && !document.querySelector('dialog[open]')) {
    event.preventDefault();
    $('sidebar').classList.add('open');
    $('search').select();
  }
});
window.addEventListener('beforeunload', event => {
  if ([...drafts.values()].some(doc => status(doc).draft)) {
    event.preventDefault();
    event.returnValue = true;
  }
});
for (const action of $('config-tools').children) action.disabled = true;
run(() => connect(sessionStorage.getItem('token')));

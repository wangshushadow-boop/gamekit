export function status({ source, live, saved }) {
  const session = live == null ? null : source === live;
  const disk = source === saved;
  return { draft: !session && !disk, session, disk };
}

// 会话和项目快照独立于撤销栈。回退始终只修改草稿。
export class Journal {
  constructor(source) {
    this.entries = [{ source, label: '打开文件' }];
    this.go(0);
  }

  get source() { return this.entries[this.index].source; }

  go(index) {
    if (!this.entries[index]) throw new RangeError('历史记录不存在');
    this.index = index;
    this.typing = false;
  }

  record(source, label, typing = false) {
    if (this.source === source) return;
    this.entries.splice(this.index + (typing && this.typing ? 0 : 1));
    this.entries.push({ source, label, time: new Date().toLocaleTimeString('zh-CN') });
    if (this.entries.length > 50) this.entries.shift();
    this.index = this.entries.length - 1;
    this.typing = typing;
  }
}

export function matches(query, ...parts) {
  const text = parts.join(' ').toLowerCase();
  return query.trim().toLowerCase().split(/\s+/).every(term => text.includes(term));
}

// 快捷区只挑选易理解的参数。取值、限制与生效时间仍由原文和服务端提供。
const common = {
  'config/motion.yaml': /^(movement\.(sprint_speed|dodge_duration_s|dodge_distance_m|crouch_speed|jump_speed|jump_hold_max_s|jump_min_speed|turn_speed)|physics\.gravity)$/,
  'config/world.yaml': /^(environment\.radius|growth\.(regrow|resource_regrow_s))$/,
  'threejs/camera.yaml': /^camera\.(min_distance|max_distance|zoom_speed|damping|min_pitch|max_pitch)$/,
};
const titles = {
  movement: '角色移动', physics: '重力与碰撞', camera: '镜头控制', growth: '资源恢复',
  environment: '地表环境', economy: '经济与交易', inventory: '背包与物品',
  combat: '战斗', action: '动作', interaction: '交互', universe: '宇宙', lod: '远景',
};
const names = {
  'movement.sprint_speed': '冲刺速度', 'movement.dodge_duration_s': '翻滚时长',
  'movement.dodge_distance_m': '翻滚距离', 'movement.crouch_speed': '蹲行与举盾速度',
  'movement.jump_speed': '蓄满起跳速度', 'movement.jump_min_speed': '短按起跳速度',
  'movement.jump_hold_max_s': '跳跃蓄力时间', 'movement.turn_speed': '转身速度',
  'physics.gravity': '重力加速度', 'growth.regrow': '浆果恢复时间',
  'growth.resource_regrow_s': '木材与石料恢复时间',
};

export function caption(field) {
  const title = names[field.path] || field.label?.split(/[，。；]/)[0] || field.path.split('.').at(-1);
  const note = (field.comment || field.label || '').replaceAll('jump_min_speed', '短按起跳速度')
    .replaceAll('jump_speed', '蓄满起跳速度');
  const unit = note.match(/(?:单位为?|，)(米\/秒²?|弧度\/秒|渲染距离|秒|米|点|千克|弧度)(?=，|。|$)/)?.[1]
    || (note.includes('模拟秒数') ? '模拟秒' : '');
  const help = note.startsWith(title + '，') ? note.slice(title.length + 1) : note;
  return { title, help: help === title ? '' : help, unit };
}

export function commonSections(fields, query, path) {
  const groups = sections(fields, query);
  const templates = fields.find(f => f.path === 'definitions')?.value;
  const include = path?.startsWith('config/definitions/actors/')
    ? /^definitions\[\d+\]\.(poise|attributes\.\w+)$/ : common[path];
  for (const group of groups) {
    const index = group.path.match(/^definitions\[(\d+)\]/)?.[1];
    const owner = templates?.[index];
    group.title = group.item?.name || group.item?.id || titles[group.path] || group.title;
    group.fields = group.fields.filter(f =>
      !owner?.abstract && !group.item?.abstract && (f.type === 'number' || f.type === 'boolean') &&
      !/(^|\.)(?:\w*version|(?:\w+_)?id|abstract|seed)$|\[\d+\]$/.test(f.path) &&
      (!include || include.test(f.path)));
  }
  return groups.filter(g => g.fields.length);
}

// 只在路径、类型和数组长度一致时逐字段对比，避免把增删错报为数值调整。
export function changes(before, after) {
  if (before.length !== after.length) return [];
  const old = new Map(before.map(field => [field.path, field]));
  const rows = [];
  for (const group of sections(after, '')) {
    for (const field of group.fields) {
      const prior = old.get(field.path);
      if (prior?.type !== field.type) return [];
      if (field.type === 'array') {
        if (prior.value.length !== field.value.length) return [];
        continue;
      }
      if (field.value === prior.value) continue;
      if (!['number', 'boolean'].includes(field.type)) return [];
      const { title, unit } = caption(field);
      const format = value => field.type === 'boolean' ? (value ? '开启' : '关闭')
        : String(value) + (unit ? ' ' + unit : '');
      const owner = group.item?.name || group.item?.id;
      rows.push({ title: owner ? owner + ' · ' + title : title, from: format(prior.value),
        to: format(field.value), timing: field.timing });
    }
  }
  return rows;
}

// 每个对象独立折叠，嵌套数组仍能逐项删除；标量数组留在父行下方。
export function sections(fields, query) {
  const result = [];
  const objects = new Map();
  for (const field of fields) {
    if (field.type === 'array') {
      field.value.forEach((item, i) => {
        if (item && typeof item === 'object') objects.set(field.path + '[' + i + ']', item);
      });
    }
    const path = field.path.match(/^(.+\[\d+\])\./)?.[1] ?? field.path.split('.')[0].split('[')[0];
    const item = objects.get(path);
    const title = [item?.name, item?.id].filter(x => x != null).join(' · ') || path;
    if (!matches(query, path, title, titles[path], names[field.path], field.path, field.label, field.comment,
      field.inherited, field.overridden, field.type === 'array' ? '' : field.value)) continue;
    if (result.at(-1)?.path !== path) result.push({ path, item, title, fields: [] });
    result.at(-1).fields.push(field);
  }
  return result;
}

// 先剥离相同首尾行，再按最长公共子序列对齐。超大替换块直接逐行展示，限制内存。
export function diff(before, after) {
  if (before === after) return [];
  const a = before.split('\n'), b = after.split('\n');
  const rows = [];
  let i = 0, j = 0, endA = a.length, endB = b.length;
  const same = () => rows.push({ old: ++i, next: ++j, line: a[i - 1] });
  while (i < endA && j < endB && a[i] === b[j]) same();
  while (endA > i && endB > j && a[endA - 1] === b[endB - 1]) { endA--; endB--; }
  const width = endB - j + 1;
  const size = width * (endA - i + 1);
  const index = (x, y) => (endA - x) * width + endB - y;
  const scores = size <= 1_000_000 ? new Uint32Array(size) : null;
  if (scores) {
    for (let x = endA - 1; x >= i; x--) {
      for (let y = endB - 1; y >= j; y--) {
        scores[index(x, y)] = a[x] === b[y] ? 1 + scores[index(x + 1, y + 1)]
          : Math.max(scores[index(x + 1, y)], scores[index(x, y + 1)]);
      }
    }
  }
  while (i < endA || j < endB) {
    if (i < endA && j < endB && a[i] === b[j]) same();
    else if (j === endB || (i < endA && (!scores || scores[index(i + 1, j)] >= scores[index(i, j + 1)]))) {
      rows.push({ old: i + 1, next: null, line: a[i++] });
    } else rows.push({ old: null, next: j + 1, line: b[j++] });
  }
  while (i < a.length) same();
  return rows;
}

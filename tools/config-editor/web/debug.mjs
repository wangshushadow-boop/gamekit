const $ = id => document.getElementById(id);
const scenes = ['地表', '太空', '室内', '副本'];
const weather = ['晴天', '雨天', '沙尘', '降雪', '大雾', '风暴'];
const kinds = ['玩家', 'NPC', '怪物', '动物', '首领'];
const attributes = { max_health: '生命上限', max_stamina: '体力上限', attack: '攻击', defense: '防御',
  movement_speed_mps: '移动速度（米/秒）' };
const number = value => Number(Number(value).toFixed(4));
const position = row => [row.x, row.y, row.z].map(number).join('，');

export function destinationOptions(rows) {
  return rows.map(({ planet, instance, kind }) => planet
    ? { id: 'planet:' + planet, name: '星球 ' + planet + ' · 自动分线' }
    : { id: 'instance:' + instance, name: scenes[kind] + ' · 实例 ' + instance });
}

export function debugCommand(player, action, fields) {
  if (!Number.isSafeInteger(player)) throw new Error('请先选择在线玩家。');
  const command = { player, action };
  for (let [key, value] of Object.entries(fields)) {
    if (key === 'destination') [key, value] = value.split(':');
    if (key !== 'definition' && key !== 'start') {
      value = Number(value);
      if (!Number.isFinite(value) || (Number.isInteger(value) && !Number.isSafeInteger(value))) {
        throw new Error('数值超出浏览器精确表示范围。');
      }
      if (key === 'rotation') value = value * Math.PI / 180;
    }
    command[key] = value;
  }
  return command;
}

export function worldChange(current, fields) {
  // 世界种子为 64 位无符号整数，沿用输入的十进制字符串。
  return { action: fields.snapshot ? 'restore' : 'create', ...fields, expected: current?.world_id ?? '', confirm: true };
}

function options(select, choices) {
  const previous = select.value;
  select.replaceChildren(...choices.map(({ name, id }) => new Option(name, id)));
  if (choices.some(row => String(row.id) === previous)) select.value = previous;
}

export function setupDebug({ choices, online }, { request, run, notice, confirmChange, element, button }) {
  let page = online ? 'scenarios' : 'world';
  let player;
  let timer;
  const menu = $('debug-menu');
  const picker = $('debug-player');
  const itemName = id => choices.items.find(row => row.id === id)?.name ?? id;
  options($('debug-actor'), choices.actors);
  options($('debug-item'), choices.items);
  options($('debug-building'), choices.buildings);
  options($('debug-weather'), weather.map((name, id) => ({ name, id })));

  function metrics(id, pairs) {
    const list = element('dl');
    for (const [name, value] of pairs) {
      const pair = element('div');
      pair.append(element('dt', name), element('dd', value));
      list.append(pair);
    }
    $(id).replaceChildren(list);
  }

  function table(id, headings, rows) {
    const view = element('table');
    const header = view.createTHead().insertRow();
    for (const title of headings) header.append(element('th', title));
    const body = view.createTBody();
    for (const values of rows) {
      const row = body.insertRow();
      values.forEach((value, index) => {
        const cell = row.insertCell();
        cell.dataset.label = headings[index];
        cell.append(value);
      });
    }
    $(id).replaceChildren(rows.length ? view : element('p', '暂无记录'));
  }

  function renderPlayer(data) {
    metrics('debug-stats', Object.entries(data.attributes).map(([name, value]) => [attributes[name] ?? name, number(value)]));
    $('player-hp').max = data.attributes.max_health;
    $('player-hp').placeholder = number(data.hp);
    table('debug-inventory', ['物品', '数量', '所在位置'], data.inventory.map(row =>
      [itemName(row.definition), row.count, (row.bag < 0 ? '装备' : data.bag_names[row.bag] || '背包 ' + (row.bag + 1))
        + ' · ' + (row.slot + 1)]));
    table('debug-quests', ['任务', '进度', '奖励'], data.quests.map(row =>
      [row.id === 'explorer' ? '探索图鉴' : row.id, row.current + ' / ' + row.target,
        row.completed ? itemName(row.definition) + ' × ' + row.count + (row.claimed ? '（已领取）' : '（待领取）') : '未完成']));
  }

  function renderActors(data) {
    const entities = $('debug-entities');
    // 仅保留同一玩家、同一实体未提交的生命值。
    const edits = new Map(Array.from(entities.querySelectorAll('input'), input => [input.id, input.value]));
    const rows = data.entities.map(row => {
      const name = choices.actors.find(entry => entry.id === row.definition)?.name ?? kinds[row.kind];
      const actions = element('div', '', 'debug-row');
      if (row.kind !== 0) {
        const hp = element('input');
        hp.id = 'hp-' + data.player + '-' + row.entity;
        hp.type = 'number';
        hp.min = 0;
        hp.max = row.max_health;
        hp.step = 'any';
        hp.required = true;
        hp.placeholder = number(row.hp);
        hp.value = edits.get(hp.id) ?? '';
        hp.setAttribute('aria-label', name + ' ' + row.entity + ' 生命值');
        actions.append(hp, button('设置生命', () => {
          if (!hp.checkValidity()) throw new Error('请输入大于 0 且不超过 ' + row.max_health + ' 的生命值。');
          return command('health', { entity: row.entity, hp: hp.value });
        }), button('移除', async () => {
          if (await confirmChange('移除' + name + ' #' + row.entity, '该角色将从当前地表及存档中移除。')) {
            await command('remove', { entity: row.entity });
          }
        }, 'danger'));
      }
      return [name + ' #' + row.entity, kinds[row.kind], number(row.hp) + ' / ' + row.max_health, position(row), actions];
    });
    table('debug-entities', ['角色', '类型', '生命', '坐标', '操作'], rows);
  }

  function renderBuildings(data) {
    const rows = data.buildings.map(row => {
      const definition = choices.buildings.find(entry => Number(entry.id) === row.kind);
      const actions = element('div', '', 'debug-row');
      if (definition?.production) {
        const start = button('开始生产', () => command('production', { building: row.building, start: true }), 'accent');
        const finish = button('完成队列', () => command('production', { building: row.building }));
        finish.disabled = !row.jobs.some(job => !job.claimable);
        actions.append(start, finish);
      }
      const jobs = row.jobs.map(job => '#' + job.id + (job.claimable ? ' 可领取' : ' 生产中'));
      return [(definition?.name ?? row.kind) + ' #' + row.building, position(row), jobs.join('、') || '—', actions];
    });
    table('debug-buildings', ['建筑', '坐标', '我的生产队列', '操作'], rows);
  }

  function renderTravel(data) {
    options($('debug-destination'), destinationOptions(data.destinations));
    $('debug-position').textContent = (data.kind === 0 ? '地表方向向量' : '局部坐标（米）') + ' · ' + position(data);
    for (const axis of ['x', 'y', 'z']) $('debug-coordinates').elements[axis].placeholder = number(data[axis]);
    $('debug-time').textContent = '当前刻度 ' + data.tick + '，每秒 50 步，只能向前推进。';
    $('debug-climate').hidden = data.kind !== 0;
    if (data.kind === 0) $('debug-day').textContent = weather[data.weather] + ' · 当天已过 ' + Math.floor(data.day_fraction * 100) + '%';
  }

  function renderScenarios(scenarios) {
    $('scenarios').replaceChildren(...scenarios.map(({ title, description, id }) => {
      const card = element('article');
      const start = button('运行预设', async () => {
        if (await confirmChange(title + ' · 玩家 ' + player, description + ' 操作将影响共用存档。')) {
          await execute('scenario', { id, player });
        }
      }, 'accent');
      start.disabled = player == null;
      card.append(element('h2', title), element('p', description), start);
      return card;
    }));
  }

  function renderMonitor(data) {
    metrics('debug-metrics', [
      ['在线玩家', data.players], ['连接数', data.connections], ['实例数', data.instances],
      ['已运行', number(data.uptime_s) + ' 秒'], ['累计步数', data.ticks],
      ['单步耗时', number(data.step_ms) + ' ms'], ['峰值耗时', number(data.peak_ms) + ' ms'],
      ['存档耗时', number(data.save_ms) + ' ms'], ['已接收', data.rx_bytes + ' B'], ['已发送', data.tx_bytes + ' B'],
    ]);
    $('debug-events').replaceChildren(...(data.events.length ? data.events : ['暂无事件']).map(text => element('p', text)));
  }

  function renderWorld({ current, snapshots, default_seed }) {
    const change = async fields => {
      const title = fields.snapshot ? '恢复快照 ' + fields.snapshot : '新建世界 · 种子 ' + fields.seed;
      if (!await confirmChange(title, current
        ? '将替换所有玩家共用的世界和角色进度。替换前会自动为当前世界创建快照。'
        : '此世界将作为所有玩家的共用存档。')) return;
      renderWorld(await request('world', worldChange(current, fields)));
      notice('已' + title + '。');
    };
    if (current) metrics('debug-current', [
      ['种子', current.seed], ['已保存刻度', current.tick], ['角色编号', current.characters.join('、') || '暂无角色'],
      ['世界编号', current.world_id],
    ]);
    else $('debug-current').replaceChildren(element('p', '尚无世界存档。'));
    $('debug-snapshot').disabled = !current;
    $('debug-snapshot').onclick = () => run(async () => {
      renderWorld(await request('world', { action: 'snapshot' }));
      notice('已创建世界快照。');
    });
    $('debug-restart').hidden = !online;
    const form = $('debug-create');
    form.hidden = online;
    if (!form.elements.seed.value) form.elements.seed.value = default_seed;
    form.onsubmit = event => {
      event.preventDefault();
      run(() => change({ seed: form.elements.seed.value }));
    };
    table('debug-snapshots', ['快照编号（UTC）', '种子', '刻度', '角色数', ...(online ? [] : ['操作'])],
      snapshots.map(row => [row.id, row.seed, row.tick, row.characters.length,
        ...(online ? [] : [button('恢复快照', () => change({ snapshot: row.id }))])]));
  }

  // 等待首次登录或查看监控时才轮询，编辑表单时保留用户输入。
  function watch() {
    clearTimeout(timer);
    timer = setTimeout(() => {
      if ($('debug').hidden || $('debug-refresh').onclick !== reload) return;
      if (document.hidden || document.body.classList.contains('busy')) return watch();
      run(async () => {
        if (page === 'monitor') {
          renderMonitor(await request('monitor', {}));
          notice('监控每 2 秒更新 · ' + new Date().toLocaleTimeString());
        } else if (player == null) {
          if ((await request('monitor', {})).players) return refresh();
        } else return;
        watch();
      });
    }, 2000);
  }

  async function refresh() {
    clearTimeout(timer);
    const scroll = $('debug').scrollTop;
    const perPlayer = page !== 'monitor' && page !== 'world';
    picker.hidden = !perPlayer;
    $('debug-summary').hidden = $('debug-empty').hidden = true;
    for (const link of menu.children) {
      const active = link.dataset.page === page;
      if (active) {
        link.setAttribute('aria-current', 'page');
        $('debug-title').textContent = link.textContent;
      } else link.removeAttribute('aria-current');
      $(link.dataset.page).hidden = true;
    }
    notice('正在读取' + $('debug-title').textContent + '…');
    if (page === 'world') renderWorld(await request('world', { action: 'list' }));
    else if (page === 'monitor') {
      renderMonitor(await request('monitor', {}));
      watch();
    }
    else {
      let data;
      try {
        data = await request('debug', { action: 'inspect', player });
      } catch (error) {
        // 玩家可能已离线。下次刷新重新列出在线玩家，绝不自动重试写操作。
        player = undefined;
        picker.replaceChildren();
        throw error;
      }
      player = data.player;
      options(picker, data.players.map(row => ({ id: row.player, name: '玩家 ' + row.player + ' · 角色 ' + row.character })));
      picker.disabled = player == null;
      if (player == null) picker.add(new Option('暂无在线玩家', ''));
      else {
        picker.value = player;
        $('debug-summary').hidden = false;
        metrics('debug-summary', [
          [scenes[data.kind] + ' · 实例 ' + data.instance, data.planet ? '星球 ' + data.planet : '角色 ' + data.character],
          ['生命', number(data.hp)], ['体力', number(data.stamina)], ['金币', data.gold],
        ]);
      }
      if (player == null || (data.kind !== 0 && ['actors', 'buildings'].includes(page))) {
        $('debug-empty').hidden = false;
        if (player == null) watch();
        $('debug-empty').textContent = player == null ? '请在游戏中加入世界，登录后将自动显示角色。'
          : '此操作仅适用于地表。请先在「传送与时间」中前往星球。';
        if (page !== 'scenarios') return notice('已刷新。');
      }
      if (page === 'scenarios') renderScenarios((await request('scenario', {})).scenarios);
      if (page === 'player') renderPlayer(data);
      if (page === 'actors') renderActors(data);
      if (page === 'buildings') renderBuildings(data);
      if (page === 'travel') renderTravel(data);
    }
    $(page).hidden = false;
    $('debug').scrollTop = scroll;
    notice('更新于 ' + new Date().toLocaleTimeString() + ' · 点击「刷新」读取最新状态。');
  }

  async function execute(endpoint, body) {
    const result = await request(endpoint, body);
    try {
      await refresh();
    } catch (error) {
      throw new Error(result.message + '，刷新失败，请勿重复提交。' + error.message);
    }
    notice(result.message + (result.entity ? ' #' + result.entity : ''));
  }

  async function command(action, fields) {
    const body = debugCommand(player, action, fields);
    if (action === 'reset_quests' && !await confirmChange('重置玩家 ' + player + ' 的任务和图鉴', '已发放的物品会保留。')) return;
    if (['time', 'weather'].includes(action) && !await confirmChange('推进世界时间', '所有玩家共用世界时间，推进后不能回拨。')) return;
    await execute('debug', body);
  }

  for (const form of $('debug').querySelectorAll('form[data-action]')) form.onsubmit = event => {
    event.preventDefault();
    const fields = Object.fromEntries(new FormData(form));
    run(() => command(form.dataset.action, fields));
  };
  for (const link of menu.children) {
    link.hidden = !online && link.dataset.page !== 'world';
    link.onclick = () => run(() => {
      page = link.dataset.page;
      $('sidebar').classList.remove('open');
      $('debug').scrollTop = 0;
      return refresh();
    });
  }
  picker.onchange = () => run(() => {
    player = Number(picker.value);
    return refresh();
  });
  const reload = () => run(refresh);
  $('debug-refresh').onclick = reload;
  return refresh;
}

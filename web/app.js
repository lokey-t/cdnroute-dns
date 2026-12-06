'use strict';
const byId = (id) => document.getElementById(id);
const text = (tag, value) => {
  const el = document.createElement(tag);
  el.textContent = value;
  return el;
};
const phases = { idle: '待机', discovering: '发现节点', benchmarking: '测速中', 'health check': '健康检查' };
let accessToken = '';
let busy = false;
let polling = false;
let connected = false;
let lastDetails = 0;

async function api(path, data) {
  const headers = { Authorization: 'Bearer ' + accessToken };
  const options = { headers, cache: 'no-store' };
  if (data !== undefined) {
    options.method = 'POST';
    headers['Content-Type'] = 'application/json';
    options.body = JSON.stringify(data);
  }
  const response = await fetch('/api/' + path, options);
  if (!response.ok) throw new Error(await response.text());
  return path === 'log' ? response.text() : response.json();
}

function render(status, settings) {
  byId('phase').textContent = status.publish_error ? '规则记录保存失败' :
    status.paused ? '测速已暂停' : status.network_busy && status.phase === 'idle' ?
      '网络繁忙，延迟自动测速' : phases[status.phase] || status.phase;
  if (settings) {
    byId('automatic').checked = status.automatic;
    byId('overlay').checked = status.overlay;
    byId('steam').checked = status.steam;
    byId('steam-doh').checked = status.steam_doh;
    byId('github').checked = status.github;
    byId('playden').checked = status.playden;
    byId('interval').value = status.interval_s / 60;
  }
  const active = byId('active');
  active.replaceChildren();
  if (!status.overlay) active.append(text('p', 'DNS 优选已关闭'));
  else if (status.active.length === 0) active.append(text('p', '当前使用常规 DNS'));
  else for (const node of status.active) {
    const card = document.createElement('div');
    card.className = 'card';
    card.append(text('b', node.provider + ' · ' + node.host), text('span', node.ip + ' · ' +
      (node.region === 'Unknown' ? '未知' : node.region) + ' · ' + node.mbps.toFixed(2) + ' MB/s' +
      (node.manual ? ' · 手动' : '')));
    active.append(card);
  }

  const rows = status.nodes.sort((a, b) => b.score - a.score).map(node => {
    const row = document.createElement('tr');
    const rate = node.attempts ? (node.success_rate * 100).toFixed(0) + '%' : '—';
    const values = [node.provider + ' · ' + node.host, node.ip, node.region === 'Unknown' ? '未知' : node.region,
      ...[node.mbps, node.tcp_ms, node.tls_ms, node.ttfb_ms, node.http_ms].map(x => x ? x.toFixed(1) : '—'),
      rate, node.score ? node.score.toFixed(1) : node.error ? '— (' + node.error + ')' : '—'];
    for (const value of values) row.append(text('td', value));
    const action = document.createElement('td');
    if (node.score > 0 && status.overlay && status.active.some(n => n.host === node.host)) {
      const button = text('button', '指定');
      button.onclick = () => run('select', { host: node.host, ip: node.ip });
      action.append(button);
    }
    row.append(action);
    return row;
  });
  byId('nodes').replaceChildren(...rows);
}

async function refresh(settings = false) {
  if (!accessToken || polling) return;
  polling = true;
  try {
    render(await api('status'), settings || !connected);
    connected = true;
    byId('dashboard').hidden = false;
    if (settings || Date.now() - lastDetails > 8500) {
      const [history, log] = await Promise.all([api('history'), api('log')]);
      byId('history').replaceChildren(...history.reverse().map(e => text('li',
        new Date(e.time * 1000).toLocaleString() + ' · ' + e.candidates + ' 个候选' +
        (e.best.length ? ' · ' + Math.max(...e.best.map(n => n.mbps)).toFixed(1) + ' MB/s' : ''))));
      byId('log').textContent = log.split('\n').slice(-150).join('\n');
      lastDetails = Date.now();
    }
  } catch (error) {
    byId('message').textContent = error.message;
    if (!connected) accessToken = '';
  } finally {
    polling = false;
  }
}

async function run(action, data = {}) {
  if (busy) return;
  busy = true;
  try {
    await api(action, data);
    byId('message').textContent = action === 'shutdown' ? '优化器正在退出' : '已保存';
    if (action === 'shutdown') {
      connected = false;
      accessToken = '';
      byId('dashboard').hidden = true;
    } else await refresh(true);
  } catch (error) { byId('message').textContent = error.message; }
  finally { busy = false; }
}

byId('auth').onsubmit = event => {
  event.preventDefault();
  accessToken = byId('token').value.trim();
  byId('token').value = '';
  byId('message').textContent = '';
  connected = false;
  byId('dashboard').hidden = true;
  refresh(true);
};
byId('settings').onsubmit = event => {
  event.preventDefault();
  run('config', { automatic: byId('automatic').checked, overlay: byId('overlay').checked,
    steam: byId('steam').checked, steam_doh: byId('steam-doh').checked,
    github: byId('github').checked, playden: byId('playden').checked,
    interval_s: Math.round(Number(byId('interval').value) * 60) });
};
document.querySelectorAll('[data-action]').forEach(button => {
  button.onclick = () => {
    const action = button.dataset.action;
    if (action === 'shutdown' && !window.confirm('停止优化器并清除优选？CDNRoute DNS 会继续提供 DNS 服务。')) return;
    run(action);
  };
});
setInterval(refresh, 2500);

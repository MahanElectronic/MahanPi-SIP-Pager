// The SIP Pager's web panel: status, settings, call log and the panel's
// password. Plain JavaScript, no outside files (the board has no internet).
// Every change goes to POST /api/settings as one JSON object; the device
// checks it and answers with an error that names the field.
'use strict';

const $ = (id) => document.getElementById(id);
const el = (tag, props = {}, children = []) => {
  const node = document.createElement(tag);
  for (const [k, v] of Object.entries(props)) {
    if (k === 'class') node.className = v;
    else if (k === 'text') node.textContent = v;
    else if (k in node && typeof v !== 'string') node[k] = v;
    else node.setAttribute(k, v);
  }
  for (const child of [].concat(children)) if (child != null) node.append(child);
  return node;
};
const fa = (value) => String(value).replace(/\d/g, (d) => '۰۱۲۳۴۵۶۷۸۹'[d]);

const ALERTS = [
  ['call', 'تماس پرستار'], ['pillow', 'زیر بالشی'], ['wc', 'سرویس بهداشتی'], ['cpr', 'کد احیا'],
];
const ALERT_NAME = Object.fromEntries(ALERTS);
const LAMP_LOOKS = [['none', 'خاموش'],
  ...[['red', 'قرمز'], ['yellow', 'زرد'], ['green', 'سبز']].flatMap(([c, n]) =>
    [['steady', 'ثابت'], ['slow', 'چشمک آرام'], ['fast', 'چشمک تند']].map(([p, t]) => [c + ':' + p, n + '، ' + t]))];
const KEY_NAMES = {
  115: 'Call (تماس پرستار)', 114: 'CPR (کد احیا)', 353: 'Done (انجام شد)', 352: 'CPR Done (پایان احیا)',
  1: 'WC (سرویس بهداشتی)', 28: 'Under Pillow (زیر بالشی)', 103: 'WC cancel (لغو سرویس)',
};
const PHASES = {
  idle: '', no_extension: 'داخلی تنظیم نشده', not_registered: 'SIP ثبت نشده', line_busy: 'خط مشغول (پیج)',
  dialing: 'در حال شماره‌گیری', ringing: 'زنگ می‌خورد', talking: 'در حال مکالمه', answered: 'پاسخ داده شد',
  waiting_redial: 'منتظر تماس دوباره',
};
const MQTT_STATES = { off: 'خاموش', connecting: 'در حال اتصال', connected: 'وصل', failed: 'وصل نیست' };
const SIP_STATES = { off: 'خاموش', progress: 'در حال ثبت', ok: 'ثبت شده', failed: 'ثبت نشده' };
const RESULTS = { answered: 'پاسخ داده شد', 'not answered': 'بی‌پاسخ', cleared: 'لغو شد', failed: 'ناموفق', page: 'پیج', declined: 'رد شد' };
const KINDS = { ...ALERT_NAME, page: 'پیج', declined: 'تماس رد شده' };

let settings = null;
let statusTimer = null;

// ---------------------------------------------------------------- requests
async function api(path, body) {
  const options = body === undefined ? {} : {
    method: 'POST', headers: { 'Content-Type': 'application/json', 'X-Pager': '1' }, body: JSON.stringify(body),
  };
  const response = await fetch(path, { credentials: 'same-origin', cache: 'no-store', ...options });
  let data = {};
  try { data = await response.json(); } catch (e) { /* empty answer */ }
  if (response.status === 401 && path !== '/api/login') { showLogin(); throw new Error('ورود لازم است'); }
  if (!response.ok) {
    const error = new Error(data.error || ('خطای ' + response.status));
    error.data = data;
    error.status = response.status;
    throw error;
  }
  return data;
}

function toast(text, bad = false) {
  const box = $('toast');
  box.textContent = text;
  box.className = 'toast' + (bad ? ' bad' : '');
  clearTimeout(toast.timer);
  toast.timer = setTimeout(() => box.classList.add('hidden'), bad ? 6000 : 2500);
}

// ---------------------------------------------------------------- login
function showLogin() {
  clearInterval(statusTimer);
  $('panel').classList.add('hidden');
  $('login').classList.remove('hidden');
  $('password').focus();
}

$('loginForm').addEventListener('submit', async (event) => {
  event.preventDefault();
  $('loginError').textContent = '';
  try {
    await api('/api/login', { password: $('password').value });
    $('password').value = '';
    start();
  } catch (e) {
    $('loginError').textContent = e.status === 429
      ? 'چند بار رمز اشتباه وارد شد؛ ' + fa(e.data.retry_after) + ' ثانیه بعد دوباره امتحان کنید.'
      : e.status === 401 ? 'رمز اشتباه است.' : e.message;
  }
});

$('logout').addEventListener('click', async () => {
  try { await api('/api/logout', {}); } catch (e) { /* already out */ }
  showLogin();
});

// ---------------------------------------------------------------- tabs
$('tabs').addEventListener('click', (event) => {
  const button = event.target.closest('button[data-tab]');
  if (!button) return;
  for (const b of $('tabs').querySelectorAll('button')) b.classList.toggle('active', b === button);
  for (const section of document.querySelectorAll('.tab')) section.classList.toggle('hidden', section.id !== 'tab-' + button.dataset.tab);
  if (button.dataset.tab === 'log') loadLog();
});

// ---------------------------------------------------------------- status
const facts = (dl, rows) => {
  dl.replaceChildren(...rows.flatMap(([k, v]) => [el('dt', { text: k }), el('dd', { class: 'ltr-value', text: v === '' || v == null ? '—' : String(v) })]));
};
const duration = (seconds) => {
  seconds = Math.max(0, Math.floor(seconds));
  const d = Math.floor(seconds / 86400), h = Math.floor(seconds % 86400 / 3600), m = Math.floor(seconds % 3600 / 60);
  return fa((d ? d + ' روز ' : '') + h + ' ساعت ' + m + ' دقیقه');
};
const clock = (at) => new Date(at * 1000).toLocaleString('fa-IR', { dateStyle: 'short', timeStyle: 'short' });
const mmss = (s) => fa(String(Math.floor(s / 60)).padStart(2, '0') + ':' + String(s % 60).padStart(2, '0'));

async function loadStatus() {
  let s;
  try { s = await api('/api/status'); } catch (e) { return; }
  $('deviceName').textContent = s.device || 'پیجر SIP';
  $('deviceLine').textContent = 'MahanPi SIP Pager ' + (s.version || '') + ' · ' + (s.network && s.network.address || '');
  const pill = $('sipPill');
  pill.className = 'pill ' + (s.sip && s.sip.state || 'off');
  pill.querySelector('b').textContent = 'SIP: ' + (SIP_STATES[s.sip && s.sip.state] || '—');

  const list = $('alerts');
  if (s.page && s.page.active) {
    list.replaceChildren(el('div', { class: 'alert page' }, [el('b', { text: 'پیج از ' + s.page.peer }), el('small', { text: mmss(s.time - s.page.since) })]));
  } else list.replaceChildren();
  if (!s.alerts || !s.alerts.length) {
    if (!list.children.length) list.append(el('p', { class: 'empty', text: 'تماس فعالی نیست.' }));
  } else {
    for (const a of s.alerts) {
      const detail = [a.extension ? 'داخلی ' + a.extension : 'بدون داخلی', a.phase ? PHASES[a.phase] : ''].filter(Boolean).join(' · ');
      list.append(el('div', { class: 'alert ' + a.code }, [
        el('div', {}, [el('b', { text: ALERT_NAME[a.code] || a.code }), el('br'), el('small', { text: detail })]),
        el('b', { text: mmss(s.time - a.since) }),
      ]));
    }
  }
  facts($('today'), [['تماس‌ها', fa(s.today.calls)], ['پیج‌ها', fa(s.today.pages)], ['تماس‌های رد شده', fa(s.today.declined)]]);
  facts($('sipFacts'), [['وضعیت', SIP_STATES[s.sip.state] + (s.sip.message ? ' (' + s.sip.message + ')' : '')], ['سرور', s.sip.server], ['داخلی', s.sip.username]]);
  const m = s.mqtt || {}, p = s.patient || {};
  facts($('mqttFacts'), [
    ['MQTT', (MQTT_STATES[m.state] || '—') + (m.why ? ' (' + m.why + ')' : m.state !== 'connected' && m.error ? ' (' + m.error + ')' : '')],
    ['سرور', m.broker || '—'], ['موضوع', m.topic || '—'],
    ['بیمار', p.error ? 'فایل نامعتبر: ' + p.error : p.entered ? 'ثبت شده' : 'ثبت نشده'],
    ['پیام آخر سرور', p.refused ? 'رد شد: ' + p.refused + (p.entered ? ' (بیمار قبلی روی صفحه است)' : '')
      : (p.not_read || []).length ? 'خوانده نشد: ' + p.not_read.join('، ') : 'درست'],
    ...((p.cut || []).length ? [['بریده شد (بیش از سقف)', p.cut.join('، ')]] : []),
    ['آخرین پیام', p.received ? new Date(p.received * 1000).toLocaleString('fa-IR') : '—'],
  ]);
  facts($('netFacts'), [['رابط', s.network.interface], ['نشانی', s.network.address], ['ماسک', s.network.netmask], ['دروازه', s.network.gateway], ['MAC', s.network.mac]]);
  facts($('deviceFacts'), [
    ['روشن از', duration(s.uptime)], ['کرنل', s.kernel], ['سریال', s.serial],
    ['چراغ سردر', !s.lamp ? '—' : !s.lamp.enabled ? 'در تنظیمات خاموش است' : !s.lamp.open ? 'باز نشد: ' + s.lamp.error
      : [['green', 'سبز'], ['yellow', 'زرد'], ['red', 'قرمز']].filter(([k]) => s.lamp[k]).map(([, n]) => n).join('، ') || 'خاموش'],
    ['صفحه', s.backlight ? fa(s.backlight.percent) + '٪' + (s.backlight.night ? '، حالت شب' : '') + (s.backlight.clock_set ? '' : '، ساعت تنظیم نشده') : '—'],
    ['کلیدها', (s.keys || []).join('، ') || 'دستگاه کلیدی پیدا نشد'],
    ['کارت صدا', (s.sound_devices || []).join('، ')],
  ]);
  $('notice').classList.toggle('hidden', !s.notice);
  $('notice').textContent = s.notice ? 'فایل تنظیمات: ' + s.notice : '';
}

document.querySelectorAll('[data-test]').forEach((button) => button.addEventListener('click', async () => {
  try { await api('/api/action', { action: 'test', alert: button.dataset.test }); toast(ALERT_NAME[button.dataset.test] + ' روشن شد'); setTimeout(loadStatus, 400); }
  catch (e) { toast(e.message, true); }
}));
$('clearAll').addEventListener('click', async () => {
  try { await api('/api/action', { action: 'clear' }); toast('همهٔ تماس‌ها لغو شد'); setTimeout(loadStatus, 400); }
  catch (e) { toast(e.message, true); }
});
$('reboot').addEventListener('click', async () => {
  if (!confirm('دستگاه دوباره راه‌اندازی شود؟')) return;
  try { await api('/api/action', { action: 'reboot' }); toast('دستگاه در حال راه‌اندازی دوباره است…'); }
  catch (e) { toast(e.message, true); }
});

// ---------------------------------------------------------------- log
async function loadLog() {
  let entries = [];
  try { entries = await api('/api/log'); } catch (e) { toast(e.message, true); return; }
  const body = $('logTable').querySelector('tbody');
  body.replaceChildren(...entries.map((e) => el('tr', {}, [
    el('td', { text: clock(e.at) }), el('td', { text: KINDS[e.kind] || e.kind }), el('td', { class: 'ltr', text: e.peer || '—' }),
    el('td', { text: RESULTS[e.result] || e.result }), el('td', { text: e.seconds ? mmss(e.seconds) : '—' }),
  ])));
  if (!entries.length) body.append(el('tr', {}, el('td', { colspan: '5', class: 'muted', text: 'هنوز تماسی ثبت نشده.' })));
}

// ---------------------------------------------------------------- forms
// Each field is [path, label, kind, extra]; path is "section.name".
const get = (path) => path.split('.').reduce((o, k) => (o == null ? undefined : o[k]), settings);

function field(path, label, kind = 'text', extra = {}) {
  const value = get(path);
  const id = 'f-' + path.replace(/\./g, '-');
  if (kind === 'check') {
    return el('label', { class: 'check' + (extra.wide ? ' wide' : '') }, [el('input', { type: 'checkbox', id, checked: !!value, 'data-path': path, 'data-kind': kind }), label]);
  }
  let input;
  if (kind === 'select') {
    input = el('select', { id, 'data-path': path, 'data-kind': kind }, extra.options.map(([v, t]) => el('option', { value: v, text: t, selected: v === value })));
  } else if (kind === 'range') {
    input = el('input', { type: 'range', id, min: String(extra.min ?? 0), max: String(extra.max ?? 100), step: String(extra.step ?? 1), value: String(value), 'data-path': path, 'data-kind': 'number' });
    const out = el('output', { text: fa(value) + (extra.unit || '') });
    input.addEventListener('input', () => { out.textContent = fa(input.value) + (extra.unit || ''); });
    return el('label', { class: extra.wide ? 'wide' : '' }, [label, el('div', { class: 'range-row' }, [input, out])]);
  } else {
    const type = kind === 'number' ? 'number' : kind === 'password' ? 'password' : 'text';
    const shown = kind === 'list' ? (value || []).join(', ') : value ?? '';
    input = el('input', { type, id, value: String(shown), 'data-path': path, 'data-kind': kind, autocomplete: 'off' });
    if (extra.ltr !== false) input.classList.add('ltr');
    if (kind === 'number') { if (extra.min != null) input.min = String(extra.min); if (extra.max != null) input.max = String(extra.max); }
    if (extra.placeholder) input.placeholder = extra.placeholder;
  }
  return el('label', { class: extra.wide ? 'wide' : '' }, [label, input, extra.hint ? el('p', { class: 'hint', text: extra.hint }) : null]);
}

const fieldset = (legend, children) => el('fieldset', {}, [el('legend', { text: legend }), ...children]);

function collect(form) {
  const out = {};
  for (const input of form.querySelectorAll('[data-path]')) {
    const path = input.dataset.path.split('.');
    let value;
    switch (input.dataset.kind) {
      case 'check': value = input.checked; break;
      case 'number': value = Number(input.value); break;
      case 'list': value = input.value.split(/[,،\s]+/).map((v) => v.trim()).filter(Boolean); break;
      default: value = input.value.trim();
    }
    let node = out;
    for (const key of path.slice(0, -1)) node = node[key] = node[key] || {};
    node[path[path.length - 1]] = value;
  }
  return out;
}

async function save(form, extra = {}) {
  const change = collect(form);
  for (const [k, v] of Object.entries(extra)) change[k] = { ...(change[k] || {}), ...v };
  const button = form.querySelector('button[type=submit]');
  button.disabled = true;
  try {
    settings = await api('/api/settings', change);
    toast('ذخیره شد');
    renderForms();
    loadStatus();
  } catch (e) {
    toast('ذخیره نشد: ' + e.message, true);
  } finally {
    button.disabled = false;
  }
}

function actions() {
  return el('div', { class: 'form-actions wide' }, [el('button', { class: 'primary', type: 'submit', text: 'ذخیره' })]);
}

const FORMS = {
  alerts() {
    return [
      el('h2', { text: 'تماس‌های پرستار' }),
      el('p', { class: 'muted small', text: 'هر کلید تماس، داخلی خودش را می‌گیرد. اولویت: کد احیا، سرویس بهداشتی، سپس تماس پرستار و زیر بالشی. زیر بالشی بدون داخلی، داخلی تماس پرستار را می‌گیرد.' }),
      ...ALERTS.map(([code, name]) => fieldset(name, [
        field('alerts.' + code + '.enabled', 'روشن', 'check'),
        field('alerts.' + code + '.extension', 'داخلی یا نشانی SIP', 'text', { placeholder: code === 'pillow' ? 'خالی: داخلی تماس پرستار' : '100' }),
      ])),
      fieldset('تماس دوباره', [
        field('alerts.redial_seconds', 'فاصلهٔ تماس دوباره (ثانیه)', 'number', { min: 5, max: 600 }),
        field('alerts.ring_timeout_seconds', 'بیشترین زمان زنگ (ثانیه)', 'number', { min: 10, max: 300 }),
      ]),
      fieldset('چراغ سردر', [
        el('p', { class: 'muted small wide', text: 'برد IO: T1 سبز (PB2، خط ۳۴)، T2 زرد (PB5، خط ۳۷)، T3 قرمز (PB3، خط ۳۵). هر رنگ الگوی بالاترین تماس روشنی را نشان می‌دهد که آن رنگ را دارد. چراغ بی شبکه هم کار می‌کند.' }),
        field('lamp.enabled', 'چراغ سردر روشن', 'check', { wide: true }),
        ...ALERTS.map(([code, name]) => field('lamp.' + code, name, 'select', { options: LAMP_LOOKS })),
        field('lamp.green_line', 'خط سبز (‎-1: وصل نیست)', 'number', { min: -1, max: 1023 }),
        field('lamp.yellow_line', 'خط زرد', 'number', { min: -1, max: 1023 }),
        field('lamp.red_line', 'خط قرمز', 'number', { min: -1, max: 1023 }),
        field('lamp.chip', 'تراشهٔ GPIO', 'text'),
        field('lamp.active_low', 'فعال با صفر', 'check'),
      ]),
      actions(),
    ];
  },
  sip() {
    return [
      el('h2', { text: 'حساب SIP' }),
      fieldset('سرور', [
        field('sip.enabled', 'SIP روشن', 'check', { wide: true }),
        field('sip.server', 'سرور (نام یا IP)', 'text', { placeholder: '192.168.1.10' }),
        field('sip.port', 'پورت', 'number', { min: 1, max: 65535 }),
        field('sip.transport', 'انتقال', 'select', { options: [['udp', 'UDP'], ['tcp', 'TCP'], ['tls', 'TLS']] }),
        field('sip.register_expires', 'دورهٔ ثبت (ثانیه)', 'number', { min: 60, max: 3600 }),
      ]),
      fieldset('حساب', [
        field('sip.username', 'داخلی (نام کاربری)', 'text'),
        field('sip.password', 'رمز SIP', 'password', { placeholder: settings.sip.has_password ? 'بدون تغییر' : '', hint: settings.sip.has_password ? 'خالی بگذارید تا رمز فعلی بماند.' : '' }),
        field('sip.display_name', 'نام نمایشی', 'text', { ltr: false }),
      ]),
      fieldset('پیج (تماس‌های ورودی)', [
        field('sip.allow_all', 'پذیرفتن پیج از همه', 'check', { wide: true }),
        field('sip.allowed_numbers', 'شماره‌های مجاز پیج (با ویرگول)', 'list', { wide: true, placeholder: '100, 101' }),
        field('sip.callers_from_server_only', 'فقط تماس‌هایی که از همین سرور می‌آیند', 'check', { wide: true }),
      ]),
      fieldset('صدا', [
        field('sip.echo_cancellation', 'حذف پژواک', 'check'),
        field('sip.codecs', 'کدک‌ها به ترتیب (PCMA, PCMU, G722, opus)', 'list', { wide: true }),
      ]),
      fieldset('MQTT (اطلاعات بیمار از سرور احضار پرستار)', [
        field('mqtt.enabled', 'MQTT روشن', 'check', { wide: true }),
        field('mqtt.host', 'سرور MQTT', 'text', { placeholder: 'خالی: همان سرور SIP', hint: 'خالی بگذارید تا همان سرور SIP به کار رود.' }),
        field('mqtt.port', 'پورت (۰: ۱۸۸۳، با TLS ۸۸۸۳)', 'number', { min: 0, max: 65535 }),
        field('mqtt.tls', 'TLS', 'check'),
        field('mqtt.ca_file', 'فایل CA (خالی: گواهی‌های سیستم)', 'text'),
        field('mqtt.username', 'نام کاربری', 'text'),
        field('mqtt.password', 'رمز', 'password', { placeholder: settings.mqtt.has_password ? 'بدون تغییر' : '', hint: settings.mqtt.has_password ? 'خالی بگذارید تا رمز فعلی بماند.' : '' }),
        field('mqtt.topic', 'موضوع بیمار', 'text', { wide: true, hint: '{extension} داخلی و {serial} سریال دستگاه است. سرور اطلاعات بیمار را retained روی این موضوع می‌فرستد؛ پیام خالی یعنی ترخیص.' }),
        field('mqtt.status_topic', 'موضوع وضعیت (online / offline)', 'text', { wide: true }),
        field('mqtt.error_topic', 'موضوع خطا (پیام بیمار ردشده یا ناقص)', 'text', { wide: true,
            hint: 'retained؛ فقط نام فیلد و علت، بدون اطلاعات بیمار. با پیام درست بعدی پاک می‌شود.' }),
      ]),
      actions(),
    ];
  },
  audio() {
    return [
      el('h2', { text: 'صدا و نمایش' }),
      fieldset('دستگاه', [
        field('device.name', 'نام دستگاه (روی صفحه)', 'text', { ltr: false }),
        field('device.language', 'زبان صفحه', 'select', { options: [['fa', 'فارسی'], ['en', 'English']] }),
      ]),
      fieldset('صدا', [
        field('audio.speaker_volume', 'بلندی بلندگو', 'range', { unit: '٪' }),
        field('audio.mic_volume', 'حساسیت میکروفون', 'range', { unit: '٪' }),
        field('audio.mixer_card', 'کارت میکسر', 'text'),
        field('audio.playback_control', 'کنترل بلندی', 'text'),
        field('audio.capture_control', 'کنترل میکروفون', 'text'),
      ]),
      fieldset('صفحه', [
        field('display.theme', 'پوسته', 'select', { options: [['classic', 'کلاسیک'], ['modern', 'مدرن']] }),
        field('display.brightness', 'روشنایی', 'range', { min: 10, unit: '٪' }),
        field('display.dim_brightness', 'روشنایی در حالت کم‌نور', 'range', { min: 0, unit: '٪' }),
        field('display.dim_after_seconds', 'کم‌نور پس از (ثانیه، ۰ = هرگز)', 'number', { min: 0, max: 3600 }),
      ]),
      fieldset('شب', [
        el('p', { class: 'muted small wide', text: 'در این ساعت‌ها صفحه کم‌نور است و فقط با فشردن کلید مدتی پرنور می‌شود؛ تماس و پیج آن را روشن نمی‌کنند. تا ساعت دستگاه تنظیم نشده، مانند روز است.' }),
        field('display.night_enabled', 'حالت شب', 'check', { wide: true }),
        field('display.night_start', 'آغاز (۲۴ ساعته، مانند 22:00)', 'text'),
        field('display.night_end', 'پایان (مانند 06:00)', 'text'),
        field('display.night_brightness', 'روشنایی شب', 'range', { min: 0, unit: '٪' }),
        field('display.night_wake_seconds', 'پرنور پس از کلید (ثانیه)', 'number', { min: 5, max: 600 }),
      ]),
      actions(),
    ];
  },
  keys() {
    const actionsList = [['none', 'هیچ'], ...ALERTS.map(([c, n]) => ['raise:' + c, 'روشن کردن: ' + n]),
      ['clear:call,pillow', 'لغو: تماس پرستار و زیر بالشی'], ['clear:wc', 'لغو: سرویس بهداشتی'], ['clear:cpr', 'لغو: کد احیا'],
      ['clear:call,pillow,wc,cpr', 'لغو: همهٔ تماس‌ها'], ['menu:down', 'منو: بعدی'], ['menu:ok', 'منو: تأیید'], ['menu:back', 'منو: بازگشت'],
      ['volume:up', 'بلندی صدا +'], ['volume:down', 'بلندی صدا −']];
    const menuList = [['', '—'], ['down', 'بعدی'], ['ok', 'تأیید'], ['back', 'بازگشت']];
    const codes = [...new Set([...Object.keys(settings.keys), ...Object.keys(settings.menu.keys)])].map(Number).sort((a, b) => a - b);
    const rows = codes.map((code) => {
      let current = settings.keys[code] || 'none';
      const options = actionsList.some(([v]) => v === current) ? actionsList : [...actionsList, [current, current]];
      const action = el('select', { 'data-key': String(code) }, options.map(([v, t]) => el('option', { value: v, text: t, selected: v === current })));
      const menu = el('select', { 'data-menu-key': String(code) }, menuList.map(([v, t]) => el('option', { value: v, text: t, selected: v === (settings.menu.keys[code] || '') })));
      return el('tr', {}, [el('td', { class: 'ltr', text: String(code) }), el('td', { text: KEY_NAMES[code] || 'K' + (code - 129) }), el('td', {}, action), el('td', {}, menu)]);
    });
    return [
      el('h2', { text: 'کلیدها' }),
      el('p', { class: 'muted small', text: 'کار هر کلید در حالت عادی و در منوی صفحه. کد احیا همیشه کار می‌کند، حتی وقتی منو باز است.' }),
      el('div', { class: 'table-wrap wide' }, el('table', { class: 'key-table' }, [
        el('thead', {}, el('tr', {}, ['کد', 'نام', 'کار', 'در منو'].map((t) => el('th', { text: t })))),
        el('tbody', {}, rows),
      ])),
      fieldset('منوی صفحه', [
        field('menu.open_key', 'کلید باز کردن منو (کد)', 'number', { min: 1, max: 767, hint: 'این کلید را نگه دارید تا منو باز شود؛ فشار کوتاه کار خودش را می‌کند.' }),
        field('menu.hold_seconds', 'مدت نگه داشتن (ثانیه)', 'number', { min: 1, max: 10 }),
        field('menu.details_key', 'کلید اطلاعات بیمار (کد، ۰ = ندارد)', 'number', { min: 0, max: 767, hint: 'همین مدت نگه دارید تا اطلاعات بیمار (patient.json) نشان داده شود؛ فشار کوتاه کار خودش را می‌کند.' }),
      ]),
      fieldset('ورودی', [
        field('input.device', 'دستگاه ورودی (خالی: خودکار)', 'text', { placeholder: '/dev/input/event0' }),
        field('input.debounce_ms', 'کمترین زمان فشار (میلی‌ثانیه)', 'number', { min: 0, max: 500 }),
        field('input.settle_ms', 'قطع کوتاه پذیرفتنی (میلی‌ثانیه)', 'number', { min: 0, max: 1000 }),
      ]),
      actions(),
    ];
  },
};

function renderForms() {
  for (const form of document.querySelectorAll('form[data-form]')) {
    form.replaceChildren(...FORMS[form.dataset.form]());
  }
}

for (const form of document.querySelectorAll('form[data-form]')) {
  form.addEventListener('submit', (event) => {
    event.preventDefault();
    const extra = {};
    if (form.dataset.form === 'keys') {
      const keys = {}, menuKeys = {};
      for (const s of form.querySelectorAll('[data-key]')) keys[s.dataset.key] = s.value;
      for (const s of form.querySelectorAll('[data-menu-key]')) if (s.value) menuKeys[s.dataset.menuKey] = s.value;
      extra.keys = keys;
      extra.menu = { keys: menuKeys };
    }
    if (form.dataset.form === 'keys') {
      // keys and menu.keys are whole tables: send them as they are.
      const change = collect(form);
      change.keys = extra.keys;
      change.menu = { ...(change.menu || {}), keys: extra.menu.keys };
      saveObject(form, change);
    } else save(form);
  });
}

async function saveObject(form, change) {
  const button = form.querySelector('button[type=submit]');
  button.disabled = true;
  try {
    settings = await api('/api/settings', change);
    toast('ذخیره شد');
    renderForms();
  } catch (e) {
    toast('ذخیره نشد: ' + e.message, true);
  } finally {
    button.disabled = false;
  }
}

// ---------------------------------------------------------------- password
$('passwordForm').addEventListener('submit', async (event) => {
  event.preventDefault();
  const result = $('pwResult');
  result.className = 'small';
  if ($('pwNew').value !== $('pwRepeat').value) { result.textContent = 'تکرار رمز با رمز تازه یکی نیست.'; result.classList.add('error'); return; }
  try {
    await api('/api/password', { current: $('pwCurrent').value, new: $('pwNew').value });
    event.target.reset();
    result.textContent = 'رمز تازه ذخیره شد. نشست‌های دیگر بسته شدند.';
    $('firstPassword').classList.add('hidden');
  } catch (e) {
    result.textContent = e.status === 403 ? 'رمز فعلی اشتباه است.' : e.message;
    result.classList.add('error');
  }
});

// ---------------------------------------------------------------- start
async function start() {
  $('login').classList.add('hidden');
  $('panel').classList.remove('hidden');
  try { settings = await api('/api/settings'); } catch (e) { return; }
  $('firstPassword').classList.toggle('hidden', !settings.web.first_password);
  renderForms();
  await loadStatus();
  clearInterval(statusTimer);
  statusTimer = setInterval(() => { if (!document.hidden) loadStatus(); }, 2000);
}

(async () => {
  try {
    const session = await api('/api/session');
    if (session.logged_in) start(); else showLogin();
  } catch (e) { showLogin(); }
})();

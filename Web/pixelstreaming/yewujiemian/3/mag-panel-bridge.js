/**
 * 地磁业务 → Pixel Streaming 左右面板映射桥
 * 数据源：8092 mag-v2（经 5500 /mag-proxy 转发）
 */
(function () {
  const PROXY = '/mag-proxy';
  const REFRESH_MS = 30000;
  const w = window;

  function text(el, value) {
    if (!el) return;
    el.textContent = value == null ? '—' : String(value);
  }

  function qs(sel, root) {
    return (root || document).querySelector(sel);
  }

  function qsa(sel, root) {
    return Array.from((root || document).querySelectorAll(sel));
  }

  function setTitle(blockSel, title) {
    const el = qs(blockSel + ' .r-head .title');
    if (el) el.textContent = title;
  }

  function pct(n, d) {
    if (!d) return 0;
    return Math.round((n * 1000) / d) / 10;
  }

  function levelBucket(level) {
    const lv = String(level || '').toLowerCase();
    if (lv === 'critical' || lv === 'urg' || lv === '紧急' || lv === '危急') return 'urg';
    if (lv === 'warning' || lv === 'sev' || lv === '严重' || lv === '重要') return 'sev';
    return 'gen';
  }

  function missionTag(status) {
    const s = String(status || '').toUpperCase();
    if (s === 'COMPLETED') return '已完成';
    if (s === 'EXECUTING' || s === 'SAMPLING') return '进行中';
    if (s === 'CANCELLED' || s === 'ABORTED') return '已取消';
    if (s === 'PENDING_REVIEW') return '待审';
    if (s === 'PUBLISHED' || s === 'APPROVED') return '可执行';
    return '例行';
  }

  function channelOf(missionType) {
    const t = String(missionType || '').toLowerCase();
    if (t.includes('gnss') || t.includes('nav')) return 'UAV';
    if (t.includes('inspect') || t.includes('corridor')) return 'ROBOT';
    if (t.includes('map')) return 'UAV';
    return 'VIDEO';
  }

  async function magGet(path) {
    const res = await fetch(PROXY + path, { headers: { Accept: 'application/json' } });
    if (!res.ok) throw new Error('HTTP ' + res.status + ' ' + path);
    const body = await res.json();
    if (body && typeof body.code === 'number' && body.code !== 200) {
      throw new Error(body.msg || 'API error ' + body.code);
    }
    return body && body.data !== undefined ? body.data : body;
  }

  /** 文案/底栏：地磁功能目录 */
  function remapChrome() {
    const h1 = qs('.topbar h1, .top-title h1, #stage h1');
    if (h1) h1.textContent = '地磁导航孪生';

    const badge = qs('.top-icons .badge');
    if (badge) badge.dataset.magBound = '1';

    setTitle('.station-panel', '地磁导航态势');
    setTitle('.env-panel', '空间天气');
    setTitle('.status-panel', '实时磁测');
    setTitle('.iot-panel', '终端与网关');
    setTitle('.work-plan-panel', '航线作业俯视');
    setTitle('.hide-eng-panel', '磁图与覆盖');
    setTitle('.uterm-panel', '磁力设备');
    setTitle('.astat-panel', '告警中心');
    setTitle('.he-cable-panel', '磁图产品台账');
    setTitle('.he-alarm-panel', '告警统计');
    setTitle('.pt-plan-panel', '飞行任务方案');
    setTitle('.pt-task-panel', '当前磁测任务');
    setTitle('.pt-result-panel', '任务结果');
    setTitle('.pt-point-panel', '航点覆盖统计');
    setTitle('.pt-alarm-panel', '告警列表');
    setTitle('.dc-diag-panel', '磁图与任务');
    setTitle('.dc-mon-panel', '空间天气与漂移');
    setTitle('.dc-health-panel', '磁测健康');
    setTitle('.dc-abn-panel', '未消告警');
    setTitle('.dc-advice-panel', '作业建议');

    const sub = qs('.station-panel .r-sub');
    if (sub) sub.innerHTML = '<span class="slash">//</span>工作台态势';

    const mapSub = qs('.hide-eng-panel .r-sub');
    if (mapSub) mapSub.innerHTML = '<span class="slash">//</span>磁图产品';

    const wpSub = qs('.work-plan-panel .r-sub');
    if (wpSub) wpSub.innerHTML = '<span class="slash">//</span>任务航线 · 俯视总览';

    const navMap = {
      '隐蔽工程': 'GIS磁图',
      '作业管控': '任务作业',
      '立体巡视': '立体巡测',
      '模拟演练': '磁场演练',
      '资料管理': '资料产品',
      '辅助决策': '智能决策'
    };
    qsa('.bottombar .nav-item').forEach((item) => {
      const raw = (item.textContent || '').replace(/\s+/g, ' ').trim();
      Object.keys(navMap).forEach((k) => {
        if (raw.endsWith(k) || raw.includes(k)) {
          const ico = item.querySelector('.ico');
          item.innerHTML = '';
          if (ico) item.appendChild(ico);
          item.appendChild(document.createTextNode(navMap[k]));
        }
      });
    });

    const drill = qsa('.bottombar .nav-item').find((n) => /磁场演练|模拟演练/.test(n.textContent || ''));
    if (drill && !drill.dataset.magBound) {
      drill.dataset.magBound = '1';
      drill.setAttribute('onclick', 'toggleDrillMode()');
    }

    const arcTitle = qs('#archiveModalTitle');
    if (arcTitle) arcTitle.textContent = '地磁资料与产品库';
    const arcDesc = qs('#archiveModal .wx-head p');
    if (arcDesc) {
      arcDesc.textContent = '映射数据中心 / 磁图产品库 / 航点照片，支持检索与预览。';
    }
  }

  function bindHomeSituation(sit, weather, gateway, metrics) {
    const kpi = (sit && sit.kpi) || {};
    const today = (sit && sit.today) || {};

    const gaugeNum = qs('.station-panel .dash-gauge-label .num');
    const gaugeUnit = qs('.station-panel .dash-gauge-label .unit');
    text(gaugeNum, kpi.openAlarms != null ? kpi.openAlarms : 0);
    text(gaugeUnit, '未消告警');

    const name = qs('.station-panel .dash-hero-name');
    if (name) name.innerHTML = '<span class="live-dot"></span>地磁导航平台';

    const metas = qsa('.station-panel .dash-hero-meta .v');
    if (metas[0]) text(metas[0], today.lastTelemetryAt || '—');
    if (metas[1]) text(metas[1], '设备 ' + (kpi.deviceOnline || 0) + '/' + (kpi.deviceTotal || 0));
    const keys = qsa('.station-panel .dash-hero-meta .k');
    if (keys[0]) text(keys[0], '最近遥测');
    if (keys[1]) text(keys[1], '终端在线');

    // 空间天气 ← space-weather
    const envVals = qsa('.env-panel .dash-env-text .value');
    const envLabels = qsa('.env-panel .dash-env-text .label');
    const labels = ['Kp指数', '近期最大Kp', '磁暴窗口', '入库行数'];
    const values = [
      (weather && weather.latestKp != null ? Number(weather.latestKp).toFixed(2) : '—') + '',
      weather && weather.maxKpRecent != null ? String(weather.maxKpRecent) : '—',
      weather && weather.stormWindow ? '是' : '否',
      metrics && metrics.dbRows != null ? String(metrics.dbRows) : '—'
    ];
    const units = ['', '', '', ''];
    envLabels.forEach((el, i) => text(el, labels[i] || ''));
    envVals.forEach((el, i) => {
      el.innerHTML = values[i] + (units[i] ? '<span>' + units[i] + '</span>' : '');
    });

    // 实时磁测 ← 任务状态分布 / 今日指标
    const chartTitle = qs('.status-panel .dash-chart-title');
    if (chartTitle) {
      chartTitle.textContent =
        '今日 ' + (today.sorties || 0) + ' 架次 · ' + (today.frames || 0) + ' 帧 · 完工 ' + (today.jobsDone || 0);
    }
    const legend = qs('.status-panel .dash-legend');
    if (legend) {
      legend.innerHTML =
        '<div class="dash-legend-item"><span class="dash-legend-dot" style="background:#ff9a3c;"></span>执行中 ' +
        (kpi.missionExecuting || 0) +
        '</div>' +
        '<div class="dash-legend-item"><span class="dash-legend-dot" style="background:#00e5ff;"></span>待审 ' +
        (kpi.missionPendingReview || 0) +
        '</div>' +
        '<div class="dash-legend-item"><span class="dash-legend-dot" style="background:#ff5b5b;"></span>失败作业 ' +
        (kpi.jobFailed || 0) +
        '</div>';
    }
    const sideLabel = qs('#sideLabel');
    text(sideLabel, '任务态势');
    const tf = qs('#transformerSelect');
    if (tf) {
      tf.innerHTML =
        '<option value="all">全部任务</option>' +
        '<option value="exec">执行中 ' +
        (kpi.missionExecuting || 0) +
        '</option>' +
        '<option value="review">待审 ' +
        (kpi.missionPendingReview || 0) +
        '</option>';
    }
    const phase = qs('#phaseGrid');
    if (phase) {
      const statusLabel = {
        DRAFT: '草稿',
        PENDING_REVIEW: '待审',
        APPROVED: '已批',
        PUBLISHED: '已发布',
        EXECUTING: '执行中',
        SAMPLING: '采样中',
        COMPLETED: '已完成',
        CANCELLED: '已取消',
        FAILED: '失败'
      };
      const rows = (sit && sit.missionStatus) || [];
      phase.innerHTML = rows
        .slice(0, 6)
        .map((r) => {
          const code = String(r.code || '');
          const label = statusLabel[code] || code;
          return (
            '<div class="dash-phase"><div class="name" title="' +
            code +
            '">' +
            label +
            '</div><div class="row"><span>数量</span><b>' +
            (r.cnt || 0) +
            '</b></div></div>'
          );
        })
        .join('');
    }

    // 终端与网关
    const iotCells = qsa('.iot-panel .dash-iot-cell');
    const online = kpi.deviceOnline || 0;
    const total = kpi.deviceTotal || 0;
    const busy = kpi.deviceBusy || 0;
    const fault = kpi.deviceFault || 0;
    const gwOnline = (gateway && gateway.onlineConnections) || 0;
    const gwTotal = (gateway && gateway.totalConnections) || 0;
    const fillIot = (cell, cur, tot, label, warn) => {
      if (!cell) return;
      const badge = qs('.dash-iot-badge', cell);
      const curEl = qs('.dash-iot-numbers .cur', cell);
      const totEl = qs('.dash-iot-numbers .total', cell);
      const lab = qs('.dash-iot-label', cell);
      const bar = qs('.dash-bar-fill', cell);
      const rate = pct(cur, tot);
      text(curEl, cur);
      if (totEl) totEl.textContent = '/ ' + tot;
      text(lab, label);
      if (badge) {
        badge.textContent = warn ? '异常 ' + warn : rate >= 80 ? '运行正常' : rate > 0 ? '部分在线' : '全部离线';
        badge.classList.toggle('alert', !!warn || rate === 0);
      }
      if (curEl) curEl.classList.toggle('alert', !!warn || rate === 0);
      if (bar) bar.style.width = Math.min(100, rate) + '%';
    };
    fillIot(iotCells[0], online, total, '采集终端 · 在线/总数', fault);
    fillIot(iotCells[1], gwOnline, gwTotal || Math.max(gwOnline, 1), '通信网关 · 在线/总会话', busy);

    // 右栏磁图产品
    const products = (sit && sit.recentProducts) || [];
    const cableList = qs('.hide-eng-panel .cable-list');
    if (cableList && products.length) {
      cableList.innerHTML = products
        .slice(0, 4)
        .map((p) => {
          const cov = p.coverageRatio != null ? Math.round(Number(p.coverageRatio) * 100) : '—';
          const statusName = { GRAY: '灰度', CURRENT: '现行', DRAFT: '草稿', PUBLISHED: '已发布', ARCHIVED: '归档' };
          return (
            '<div class="cable-card"><div class="cable-hd"><div class="cable-ico-svg" aria-hidden="true"><i class="ph-duotone ph-map-trifold"></i></div><div class="cable-title">' +
            (p.name || p.mapCode || '磁图') +
            '</div></div><div class="cable-sec"><div class="cable-metrics" style="padding-left:0"><div class="m">编号：<b>' +
            (p.mapCode || '—') +
            '</b></div><div class="m">版本：<b>' +
            (p.version || '—') +
            '</b></div><div class="m">覆盖：<b>' +
            cov +
            '</b><span class="u">%</span></div><div class="m">状态：<b>' +
            (statusName[p.status] || p.status || '—') +
            '</b></div></div></div></div>'
          );
        })
        .join('');
    } else if (cableList) {
      const metrics = qsa('.hide-eng-panel .cable-metrics b');
      // fallback KPI cards
      text(qs('.hide-eng-panel .cable-title'), '磁图产品');
    }

    // 磁力设备环
    const termTotal = qs('.uterm-panel .uterm-total .num');
    text(termTotal, online + ' / ' + total);
    const onlineLbl = qs('.uterm-panel .online-lbl');
    if (onlineLbl) onlineLbl.innerHTML = '在线率<b>' + pct(online, total).toFixed(1) + '%</b>';
    const usecTitles = qsa('.uterm-panel .usec-title');
    const usecNames = qsa('.uterm-panel .uname');
    const usecVals = qsa('.uterm-panel .uval');
    if (usecTitles[0]) text(usecTitles[0], '终端状态');
    if (usecTitles[1]) text(usecTitles[1], '作业负载');
    if (usecNames[0]) text(usecNames[0], '在线/故障');
    if (usecNames[1]) text(usecNames[1], '繁忙/生产中');
    if (usecVals[0]) usecVals[0].innerHTML = '在线数/故障：<b>' + online + '/' + fault + '</b>';
    if (usecVals[1]) usecVals[1].innerHTML = '繁忙/作业：<b>' + busy + '/' + (kpi.jobRunning || 0) + '</b>';

    // 告警计数
    return { openAlarms: kpi.openAlarms || 0 };
  }

  function bindAlarms(alarmData) {
    const rows = (alarmData && (alarmData.rows || alarmData.list)) || [];
    let gen = 0,
      sev = 0,
      urg = 0;
    const byType = {};
    rows.forEach((a) => {
      const b = levelBucket(a.level);
      if (b === 'urg') urg += 1;
      else if (b === 'sev') sev += 1;
      else gen += 1;
      const key = a.alarmType || a.source || '其它';
      byType[key] = (byType[key] || 0) + 1;
    });
    text(qs('#numGen'), gen);
    text(qs('#numSev'), sev);
    text(qs('#numUrg'), urg);
    text(qs('#heNumGen'), gen);
    text(qs('#heNumSev'), sev);
    text(qs('#heNumUrg'), urg);
    const badge = qs('.top-icons .badge');
    if (badge) text(badge, gen + sev + urg);
    const ticker = qs('#searchWrapHome .ticker');
    if (ticker) {
      const total = gen + sev + urg;
      const msg = total
        ? '未消告警 ' + total + ' 条 · 一般 ' + gen + ' · 严重 ' + sev + ' · 紧急 ' + urg
        : '当前无未消告警，磁图与终端数据已同步';
      ticker.innerHTML = '<span class="ticker-dot"></span>' + msg;
    }

    const bars = qs('#alarmBars');
    if (bars && typeof echarts !== 'undefined') {
      const chart = echarts.getInstanceByDom(bars) || echarts.init(bars);
      const entries = Object.keys(byType)
        .map((k) => ({ name: k, value: byType[k] }))
        .sort((a, b) => b.value - a.value)
        .slice(0, 5);
      chart.setOption({
        grid: { left: 90, right: 20, top: 8, bottom: 8 },
        xAxis: { type: 'value', show: false },
        yAxis: {
          type: 'category',
          data: entries.map((e) => e.name).reverse(),
          axisLabel: { color: '#9fc2da', fontSize: 11 }
        },
        series: [
          {
            type: 'bar',
            data: entries.map((e) => e.value).reverse(),
            barWidth: 10,
            itemStyle: { color: '#00e5ff', borderRadius: [0, 4, 4, 0] },
            label: { show: true, position: 'right', color: '#eaf6ff' }
          }
        ]
      });
    }

    return { gen, sev, urg, rows };
  }

  function bindPatrol(missions, alarmPack) {
    const rows = (missions && (missions.rows || missions.list)) || [];
    const plans = rows.map((m, i) => ({
      id: m.id || i + 1,
      tag: missionTag(m.status),
      name: m.name || m.code || '任务',
      status: ['EXECUTING', 'SAMPLING', 'PUBLISHED', 'APPROVED'].includes(String(m.status || '').toUpperCase())
        ? '可执行'
        : missionTag(m.status),
      channel: channelOf(m.missionType),
      pointCount: Math.max(8, Math.round(Number(m.progress) || 0)),
      estMin: 20,
      priority: m.priority === 'high' ? '高' : m.priority === 'low' ? '低' : '中',
      schedule: m.publishTime || m.createdAt || '',
      runnable: ['EXECUTING', 'SAMPLING', 'PUBLISHED', 'APPROVED'].includes(String(m.status || '').toUpperCase())
    }));

    const results = rows.slice(0, 8).map((m, i) => ({
      id: m.id || i + 1,
      tag: missionTag(m.status),
      name: m.name || m.code,
      time: m.updatedAt || m.publishTime || m.createdAt || '',
      ratio: (m.progress != null ? m.progress : 0) + '%',
      duration: '—',
      defect: 0,
      abnormal: String(m.status || '').toUpperCase() === 'FAILED' ? 1 : 0
    }));

    const exec = rows.find((m) => /EXECUTING|SAMPLING/i.test(m.status || '')) || rows[0];
    const points = {
      total: rows.length * 12 || 48,
      patrolled: rows.reduce((s, m) => s + Math.round(((Number(m.progress) || 0) / 100) * 12), 0),
      classes: [
        { key: 'I', done: plans.filter((p) => p.priority === '高').length, total: Math.max(1, plans.length) },
        { key: 'II', done: plans.filter((p) => p.priority === '中').length, total: Math.max(1, plans.length) },
        { key: 'III', done: plans.filter((p) => p.priority === '低').length, total: Math.max(1, plans.length) }
      ]
    };

    const alarms = (alarmPack.rows || []).slice(0, 12).map((a, i) => ({
      id: String(a.id || i),
      level: levelBucket(a.level),
      title: a.message || a.alarmType || '告警',
      device: a.deviceId || a.source || '—',
      point: a.alarmType || '—',
      time: (a.createdAt || '').slice(11, 19) || '—',
      ack: String(a.status || '').toLowerCase() !== 'open'
    }));

    if (w.MagSceneData && typeof w.MagSceneData.replacePatrol === 'function') {
      w.MagSceneData.replacePatrol({ plans, results, points, alarms, current: exec });
    } else {
      // DOM fallback
      text(qs('#ptPlanTotal'), plans.length);
      text(qs('#ptPlanRunnable'), plans.filter((p) => p.runnable).length);
      text(qs('#ptPlanToday'), plans.filter((p) => /EXECUTING|SAMPLING|PUBLISHED/i.test(p.status)).length);
      text(qs('#ptAlarmGen'), alarmPack.gen || 0);
      text(qs('#ptAlarmSev'), alarmPack.sev || 0);
      text(qs('#ptAlarmUrg'), alarmPack.urg || 0);
      if (exec) {
        text(qs('#ptTaskName'), exec.name || '—');
        text(qs('#ptTaskId'), exec.code || '—');
        text(qs('#ptTaskStart'), exec.publishTime || exec.createdAt || '—');
        text(qs('#ptTaskPct'), (exec.progress || 0) + '%');
        const bar = qs('#ptTaskBar');
        if (bar) bar.style.width = (exec.progress || 0) + '%';
        text(qs('#ptTaskStatus'), missionTag(exec.status));
        text(qs('#ptTaskPathType'), exec.missionType || '—');
        text(qs('#ptTaskDevice'), exec.createdBy || '—');
      }
    }
  }

  function bindMaps(mapData, alarmPack) {
    const rows = (mapData && (mapData.rows || mapData.list)) || [];
    if (w.MagSceneData && typeof w.MagSceneData.replaceHideEng === 'function') {
      w.MagSceneData.replaceHideEng(rows, alarmPack);
      return;
    }
    const body = qs('#heCableBody');
    if (!body) return;
    body.innerHTML = rows
      .map(
        (p) =>
          '<tr><td>' +
          (p.mapCode || p.id) +
          '</td><td>' +
          (p.name || '—') +
          '</td><td>' +
          (p.version || '—') +
          '</td><td>' +
          (p.status || '—') +
          '</td><td>' +
          (p.coverageRatio != null ? Math.round(Number(p.coverageRatio) * 100) + '%' : '—') +
          '</td><td>' +
          (p.resolutionM || '—') +
          '</td></tr>'
      )
      .join('');
    text(qs('#heTotalText'), '共 ' + rows.length + ' 条磁图产品');
  }

  function bindArchive(dataList, products) {
    const files = [];
    ((dataList && dataList.rows) || []).forEach((d, i) => {
      files.push({
        id: d.id || 'D' + i,
        name: (d.dataType || '数据') + ' · ' + (d.missionCode || d.deviceSn || ''),
        stage: 'BUILD',
        cat: d.dataType || '采集数据',
        size: d.sizeLabel || '—',
        time: d.fileTime || '',
        status: d.hashStatus || 'OK'
      });
    });
    ((products && products.rows) || products || []).forEach((p, i) => {
      files.push({
        id: p.id || 'M' + i,
        name: (p.name || p.mapCode || '磁图') + ' ' + (p.version || ''),
        stage: p.status === 'PUBLISHED' ? 'FINISH' : 'DESIGN',
        cat: '磁图产品',
        size: p.resolutionM ? p.resolutionM + 'm' : '—',
        time: p.publishedAt || p.updatedAt || '',
        status: p.status || '—'
      });
    });
    if (w.MagSceneData && typeof w.MagSceneData.replaceArchive === 'function') {
      w.MagSceneData.replaceArchive(files);
    }
  }

  function esc(s) {
    return String(s == null ? '' : s)
      .replace(/&/g, '&amp;')
      .replace(/</g, '&lt;')
      .replace(/>/g, '&gt;')
      .replace(/"/g, '&quot;');
  }

  function mapProducts(maps, sit) {
    const rows = (maps && (maps.rows || maps.list)) || (sit && sit.recentProducts) || [];
    return Array.isArray(rows) ? rows : [];
  }

  function driftOf(product) {
    let parsed = {};
    try {
      parsed = JSON.parse((product && product.driftParams) || '{}');
    } catch (_) {
      parsed = {};
    }
    const off = (parsed && parsed.offsets) || {};
    return [Number(off.bx) || 0, Number(off.by) || 0, Number(off.bz) || 0];
  }

  function drawDcChart(pack) {
    const el = qs('#dcGasChart');
    if (!el || typeof echarts === 'undefined' || !pack) return;
    const chart = echarts.getInstanceByDom(el) || echarts.init(el);
    const view = w.__dcView || { chart: 'frames' };
    const sit = pack.sit || {};
    const products = mapProducts(pack.maps, sit);
    const selected = products.find((p) => String(p.id) === String(view.mapId)) || products[0] || {};
    const axis = {
      axisLabel: { color: '#7fa8c4', fontSize: 10 },
      axisLine: { lineStyle: { color: 'rgba(0,229,255,.25)' } },
      splitLine: { lineStyle: { color: 'rgba(0,229,255,.12)', type: 'dashed' } }
    };
    if (view.chart === 'drift') {
      const vals = driftOf(selected);
      chart.setOption(
        {
          backgroundColor: 'transparent',
          grid: { left: 36, right: 8, top: 16, bottom: 24 },
          xAxis: Object.assign({ type: 'category', data: ['Bx', 'By', 'Bz'] }, axis),
          yAxis: Object.assign({ type: 'value' }, axis),
          series: [
            {
              type: 'bar',
              data: vals,
              barWidth: 18,
              itemStyle: { color: '#00e5ff', borderRadius: [4, 4, 0, 0] }
            }
          ]
        },
        true
      );
    } else {
      const trend = sit.trend || [];
      chart.setOption(
        {
          backgroundColor: 'transparent',
          grid: { left: 32, right: 8, top: 16, bottom: 24 },
          xAxis: Object.assign(
            {
              type: 'category',
              data: trend.map((t) => String(t.day || '').slice(5))
            },
            axis
          ),
          yAxis: Object.assign({ type: 'value' }, axis),
          series: [
            {
              type: 'line',
              smooth: 0.3,
              showSymbol: false,
              data: trend.map((t) => Number(t.frames) || 0),
              lineStyle: { width: 2, color: '#00e5ff' },
              areaStyle: { color: 'rgba(0,229,255,.16)' }
            }
          ]
        },
        true
      );
    }
    w.__dcChart = chart;
  }

  function bindDecision(sit, alarmPack, metrics, weather, maps) {
    const kpi = (sit && sit.kpi) || {};
    const score = Math.max(
      0,
      Math.min(100, 100 - (kpi.openAlarms || 0) * 8 - (kpi.deviceFault || 0) * 6 - (kpi.jobFailed || 0) * 10)
    );
    text(qs('#dcHealthScore'), score);
    text(qs('#dcHealthTime'), (sit && sit.generatedAt) || '—');
    const shield = qs('#dcShield');
    if (shield) {
      shield.textContent = score >= 90 ? '健康' : score >= 70 ? '注意' : score >= 40 ? '异常' : '严重';
    }
    text(qs('#dcHealthDesc'), score >= 90 ? '磁测态势可作业' : '存在告警或故障终端，建议先复核');
    const needle = qs('#dcNeedle');
    if (needle) needle.style.left = score + '%';
    text(qs('#dcHealthOnline'), (kpi.deviceOnline || 0) + '/' + (kpi.deviceTotal || 0));
    text(qs('#dcHealthMission'), kpi.missionExecuting || 0);
    text(qs('#dcHealthMap'), (kpi.mapProductCurrent || 0) + '/' + (kpi.mapProductTotal || 0));
    const hint = qs('#dcHealthHint');
    if (hint) {
      hint.textContent = weather && weather.stormWindow
        ? '磁暴窗口已打开'
        : (kpi.deviceFault || 0)
          ? '故障终端 ' + kpi.deviceFault + ' 台'
          : '终端链路可作业';
    }

    const products = mapProducts(maps, sit);
    const statusName = { GRAY: '灰度', CURRENT: '现行', DRAFT: '草稿', PUBLISHED: '已发布', ARCHIVED: '归档' };
    const mapList = qs('#dcMapList');
    if (mapList) {
      mapList.innerHTML = products.length
        ? products
            .slice(0, 6)
            .map((p) => {
              const cov = p.coverageRatio != null ? Math.round(Number(p.coverageRatio) * 100) + '%' : '—';
              const res = p.resolutionM != null ? p.resolutionM + ' m' : '—';
              const unc = p.uncertaintyM != null ? p.uncertaintyM + ' m' : '—';
              return (
                '<div class="dc-row"><div class="nm"><b>' +
                esc(p.name || p.mapCode || '磁图') +
                '</b><span>' +
                esc(p.mapCode || '') +
                ' · ' +
                esc(p.version || '') +
                '</span></div><div class="vals"><em>' +
                esc(statusName[p.status] || p.status || '—') +
                '</em><span>覆盖 ' +
                cov +
                '</span><span>分辨率 ' +
                res +
                '</span><span>不确定度 ' +
                unc +
                '</span></div></div>'
              );
            })
            .join('')
        : '<div class="dc-empty">暂无磁图产品</div>';
    }
    text(
      qs('#dcRatioConcl'),
      '磁图 ' + (kpi.mapProductTotal || products.length) + ' 幅 · 现行 ' + (kpi.mapProductCurrent || 0) + ' 幅'
    );

    const missionName = {
      DRAFT: '草稿',
      PENDING_REVIEW: '待审',
      APPROVED: '已批',
      PUBLISHED: '已发布',
      EXECUTING: '执行中',
      SAMPLING: '采样中',
      COMPLETED: '已完成',
      CANCELLED: '已取消',
      FAILED: '失败'
    };
    const chips = qs('#dcMissionChips');
    if (chips) {
      const rows = (sit && sit.missionStatus) || [];
      chips.innerHTML = rows
        .map((r) => '<span class="dc-chip"><b>' + (r.cnt || 0) + '</b>' + esc(missionName[r.code] || r.code) + '</span>')
        .join('');
    }
    const todoEl = qs('#dcTodoList');
    if (todoEl) {
      const todos = (sit && sit.todos) || [];
      todoEl.innerHTML = todos.length
        ? todos
            .slice(0, 5)
            .map(
              (t) =>
                '<div class="dc-row"><div class="nm"><b>' +
                esc(t.text) +
                '</b><span>' +
                (t.done ? '已处理' : '待处理') +
                '</span></div></div>'
            )
            .join('')
        : '<div class="dc-empty">暂无待办</div>';
    }
    text(
      qs('#dcDuvalConcl'),
      '执行中 ' +
        (kpi.missionExecuting || 0) +
        ' · 待审 ' +
        (kpi.missionPendingReview || 0) +
        ' · 失败作业 ' +
        (kpi.jobFailed || 0)
    );

    text(qs('#dcKp'), weather && weather.latestKp != null ? Number(weather.latestKp).toFixed(2) : '—');
    text(qs('#dcWeatherTime'), '观测 ' + ((weather && (weather.observedAt || weather.source)) || '—'));
    const kpis = qs('#dcWeatherKpis');
    if (kpis) {
      const cells = [
        ['最新 Kp', weather && weather.latestKp != null ? Number(weather.latestKp).toFixed(2) : '—'],
        ['近期最大', weather && weather.maxKpRecent != null ? weather.maxKpRecent : '—'],
        ['磁暴窗口', weather && weather.stormWindow ? '已打开' : '未打开'],
        ['遥测库', metrics && metrics.dbRows != null ? metrics.dbRows + ' 行' : '—']
      ];
      kpis.innerHTML = cells
        .map((c) => '<div class="dc-kpi"><span>' + c[0] + '</span><b>' + esc(c[1]) + '</b></div>')
        .join('');
    }
    const note = qs('#dcWeatherNote');
    if (note) note.textContent = (weather && weather.note) || 'Kp 反映全球地磁活动，不是测点总场。';

    const view = w.__dcView || (w.__dcView = { chart: 'frames', mapId: null });
    if (!products.some((p) => String(p.id) === String(view.mapId)) && products[0]) view.mapId = products[0].id;
    const devBox = qs('#decisionDevices');
    if (devBox) {
      devBox.innerHTML = products
        .slice(0, 4)
        .map((p) => {
          const on = String(p.id) === String(view.mapId) ? ' is-on' : '';
          const full = String(p.name || p.mapCode || '磁图');
          const name = full.replace(/磁图$/, '').slice(0, 6);
          return '<button type="button" class="dc-dev-btn' + on + '" data-map="' + esc(p.id) + '" title="' + esc(full) + '">' + esc(name) + '</button>';
        })
        .join('');
      if (!devBox.dataset.bound) {
        devBox.dataset.bound = '1';
        devBox.addEventListener('click', (e) => {
          const btn = e.target.closest('[data-map]');
          if (!btn) return;
          view.mapId = btn.getAttribute('data-map');
          const pack = w.__magDecision;
          if (pack) bindDecision(pack.sit, pack.alarmPack, pack.metrics, pack.weather, pack.maps);
        });
      }
    }
    const sel = qs('#dcGasSelect');
    if (sel) {
      if (!sel.dataset.bound) {
        sel.innerHTML = '<option value="frames">近7日帧数</option><option value="drift">漂移分量</option>';
        sel.dataset.bound = '1';
        sel.addEventListener('change', () => {
          view.chart = sel.value || 'frames';
          drawDcChart(w.__magDecision);
        });
      }
      sel.value = view.chart || 'frames';
    }

    text(qs('#dcAbnMon'), (alarmPack && alarmPack.gen) || 0);
    text(qs('#dcAbnRun'), (alarmPack && alarmPack.sev) || 0);
    text(qs('#dcAbnUrg'), (alarmPack && alarmPack.urg) || 0);
    text(qs('#dcAbnDef'), kpi.deviceFault || 0);
    const alarmRows = (alarmPack && alarmPack.rows) || [];
    const openRows = alarmRows.filter((a) => String(a.status || '').toLowerCase() === 'open');
    const shown = (openRows.length ? openRows : alarmRows).slice(0, 5);
    const alarmList = qs('#dcAlarmList');
    if (alarmList) {
      const lvName = { urg: '紧急', sev: '严重', gen: '一般' };
      alarmList.innerHTML = shown.length
        ? shown
            .map((a) => {
              const lv = levelBucket(a.level);
              return '<div class="dc-alarm ' + lv + '"><b>' + lvName[lv] + '</b><span>' + esc(a.message || a.alarmType || '告警') + '</span></div>';
            })
            .join('')
        : '<div class="dc-empty">当前无未消告警</div>';
    }

    const lines = [];
    if (weather && weather.stormWindow) lines.push('磁暴窗口已打开，高精度复测建议改期。');
    else lines.push('磁暴窗口未打开，可安排静日标定与复测。');
    const offline = Math.max(0, (kpi.deviceTotal || 0) - (kpi.deviceOnline || 0));
    if (offline) lines.push('离线终端 ' + offline + ' 台，确认链路后再派飞。');
    if (kpi.jobFailed) lines.push('失败作业 ' + kpi.jobFailed + ' 条，优先复核航线与入库。');
    if (kpi.openAlarms) lines.push('未消告警 ' + kpi.openAlarms + ' 条，先处理严重项。');
    const todo = ((sit && sit.todos) || []).find((t) => !t.done);
    if (todo && todo.text) lines.push(todo.text);
    text(
      qs('#dcAdviceTitle'),
      weather && weather.stormWindow ? '先避开磁暴窗口' : (kpi.openAlarms || 0) > 0 ? '先处理未消告警' : '态势可继续磁测'
    );
    const advice = qs('#dcAdviceList');
    if (advice) advice.innerHTML = lines.slice(0, 4).map((s) => '<li>' + esc(s) + '</li>').join('');
    text(
      qs('#dcAdviceText'),
      '在线 ' + (kpi.deviceOnline || 0) + '/' + (kpi.deviceTotal || 0) + ' · 遥测库 ' + ((metrics && metrics.dbRows) || 0) + ' 行'
    );

    w.__magDecision = { sit: sit, alarmPack: alarmPack, metrics: metrics, weather: weather, maps: maps };
    drawDcChart(w.__magDecision);
  }

  async function refreshAll() {
    try {
      const [sit, alarms, devices, missions, maps, weather, gateway, metrics, dataList] = await Promise.all([
        magGet('/mag/dashboard/situation'),
        magGet('/mag/alarm/list?pageNum=1&pageSize=50'),
        magGet('/mag/device/list?pageNum=1&pageSize=50'),
        magGet('/mag/mission/list?pageNum=1&pageSize=50'),
        magGet('/mag/mapprod/list?pageNum=1&pageSize=50'),
        magGet('/mag/monitor/space-weather').catch(() => null),
        magGet('/mag/gateway/live/summary').catch(() => null),
        magGet('/mag/monitor/metrics').catch(() => null),
        magGet('/mag/data/list?pageNum=1&pageSize=40').catch(() => null)
      ]);

      remapChrome();
      bindHomeSituation(sit, weather, gateway, metrics);
      const alarmPack = bindAlarms(alarms);
      bindPatrol(missions, alarmPack);
      bindMaps(maps, alarmPack);
      bindArchive(dataList, maps);
      bindDecision(sit, alarmPack, metrics, weather, maps);

      // 设备树：用地磁终端替换
      const deviceRows = (devices && devices.rows) || [];
      if (deviceRows.length && Array.isArray(w.DEVICE_TREE)) {
        w.DEVICE_TREE.length = 0;
        w.DEVICE_TREE.push({
          label: '地磁采集终端',
          deviceId: 'MAG-ROOT',
          deviceType: '磁力设备',
          threeMeshName: '',
          cameraChannel: '',
          stationArea: '全域',
          children: deviceRows.map((d) => ({
            label: (d.sn || d.id) + ' · ' + (d.model || ''),
            deviceId: d.sn || String(d.id),
            deviceType: '磁力设备',
            threeMeshName: '',
            cameraChannel: '',
            stationArea: d.onlineStatus || '',
            children: []
          }))
        });
        if (typeof w.initDeviceTree === 'function') {
          try {
            w.initDeviceTree();
          } catch (_) {}
        }
      }

      w.__magPanelLast = { at: Date.now(), sit, alarmPack };
      if (document.body.classList.contains('mode-drill') && typeof w.fillDrill === 'function') {
        w.fillDrill();
      }
      console.info('[mag-panel-bridge] synced', {
        devices: deviceRows.length,
        missions: ((missions && missions.rows) || []).length,
        alarms: ((alarms && alarms.rows) || []).length,
        maps: ((maps && maps.rows) || []).length
      });
    } catch (err) {
      console.warn('[mag-panel-bridge] refresh failed', err);
      remapChrome();
      if (typeof w.showToast === 'function') {
        w.showToast('地磁数据同步失败：检查 8092 /mag-proxy');
      }
    }
  }

  function boot() {
    remapChrome();
    refreshAll();
    setInterval(refreshAll, REFRESH_MS);
    // 模式切换后再刷一次，确保专用面板拿到最新数据
    ['toggleHideEngMode', 'togglePatrolMode', 'toggleArchiveMode', 'toggleDecisionMode', 'toggleWorkMode', 'toggleDrillMode'].forEach(
      (name) => {
        const raw = w[name];
        if (typeof raw !== 'function' || raw.__magWrapped) return;
        const wrapped = function () {
          const ret = raw.apply(this, arguments);
          setTimeout(refreshAll, 80);
          return ret;
        };
        wrapped.__magWrapped = true;
        w[name] = wrapped;
      }
    );
  }

  if (document.readyState === 'loading') {
    document.addEventListener('DOMContentLoaded', () => setTimeout(boot, 50));
  } else {
    setTimeout(boot, 120);
  }

  w.MagPanelBridge = { refresh: refreshAll, remapChrome };
})();

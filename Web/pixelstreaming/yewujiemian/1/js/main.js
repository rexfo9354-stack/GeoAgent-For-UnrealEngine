/**
 * 东方电机智慧车间运营中心 — main.js
 */
(function () {
  "use strict";

  const FLOW_DATA = [
    { idx: "01", name: "工位03", sub: "定子叠装", speed: "15m/min", status: "运行中" },
    { idx: "02", name: "熔炼炉", sub: "合金熔炼", speed: "8m/min", status: "运行中" },
    { idx: "03", name: "工位02", sub: "线圈绕制", speed: "12m/min", status: "运行中" },
    { idx: "04", name: "旋转冲床", sub: "冲片成型", speed: "10m/min", status: "运行中" },
    { idx: "05", name: "工位05", sub: "绝缘处理", speed: "6m/min", status: "运行中" },
    { idx: "06", name: "焊接工位", sub: "端环焊接", speed: "18m/min", status: "运行中" },
    { idx: "07", name: "检测台", sub: "电气试验", speed: "5m/min", status: "运行中" },
    { idx: "08", name: "涂装线", sub: "表面处理", speed: "9m/min", status: "运行中" }
  ];

  const ORDERS = [
    { seq: 1, projectNo: "DF-HY-2026-031", materialCode: "DF.ROTOR.8801", materialName: "磁力终端转子", orderNo: "PO-2026-0812", planQty: 4, doneQty: 0, planDate: "2026-09-15", workOrder: "WO-8801-01", workCenter: "转子装配线", status: "已发布" },
    { seq: 2, projectNo: "DF-ST-2026-028", materialCode: "DF.STATOR.7602", materialName: "汽轮发电机定子", orderNo: "PO-2026-0808", planQty: 2, doneQty: 0, planDate: "2026-09-28", workOrder: "WO-7602-03", workCenter: "定子叠装区", status: "已发布" },
    { seq: 3, projectNo: "DF-LP-2026-019", materialCode: "DF.LAM.A1200", materialName: "冲片组件 A型", orderNo: "PO-2026-0801", planQty: 1200, doneQty: 860, planDate: "2026-08-25", workOrder: "WO-A1200-12", workCenter: "冲片成型线", status: "生产中" },
    { seq: 4, projectNo: "DF-EX-2026-014", materialCode: "DF.EXC.CAB06", materialName: "励磁系统机柜", orderNo: "PO-2026-0795", planQty: 6, doneQty: 0, planDate: "2026-10-10", workOrder: "WO-CAB06-02", workCenter: "电气装配区", status: "已发布" },
    { seq: 5, projectNo: "DF-CL-2026-022", materialCode: "DF.COOL.ASSY8", materialName: "冷却器总成", orderNo: "PO-2026-0788", planQty: 8, doneQty: 3, planDate: "2026-08-30", workOrder: "WO-ASSY8-05", workCenter: "冷却器工位", status: "生产中" },
    { seq: 6, projectNo: "DF-BR-2026-011", materialCode: "DF.BRG.SEAT16", materialName: "轴承座加工件", orderNo: "PO-2026-0770", planQty: 16, doneQty: 0, planDate: "2026-09-05", workOrder: "WO-SEAT16-01", workCenter: "机加工中心", status: "已发布" }
  ];

  const charts = [];

  function pad(n) {
    return n < 10 ? "0" + n : String(n);
  }

  function updateClock() {
    const el = document.getElementById("liveClock");
    if (!el) return;
    const now = new Date();
    const weekdays = ["星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六"];
    const y = now.getFullYear();
    const m = pad(now.getMonth() + 1);
    const d = pad(now.getDate());
    const h = pad(now.getHours());
    const mi = pad(now.getMinutes());
    const s = pad(now.getSeconds());
    el.textContent = y + "-" + m + "-" + d + " " + weekdays[now.getDay()] + " " + h + ":" + mi + ":" + s;
  }

  function bindNav() {
    const nav = document.getElementById("mainNav");
    if (!nav) return;
    nav.addEventListener("click", function (e) {
      const btn = e.target.closest(".nav-tab");
      if (!btn) return;
      nav.querySelectorAll(".nav-tab").forEach(function (t) {
        t.classList.remove("active");
      });
      btn.classList.add("active");
    });
  }

  function renderFlow() {
    const list = document.getElementById("flowList");
    if (!list) return;
    list.innerHTML = FLOW_DATA.map(function (item) {
      return (
        '<article class="flow-card">' +
          '<div class="flow-thumb" aria-hidden="true"></div>' +
          '<div class="flow-idx">' + item.idx + "</div>" +
          '<div class="flow-body">' +
            '<div class="flow-name">' + item.name + "</div>" +
            '<div class="flow-sub">' + item.sub +
              (item.speed ? ("<br>" + item.speed) : "") +
            "</div>" +
          "</div>" +
          '<span class="flow-status">' + item.status + "</span>" +
        "</article>"
      );
    }).join("");
  }

  function renderOrders() {
    const body = document.getElementById("ordersBody");
    if (!body) return;
    body.innerHTML = ORDERS.map(function (o) {
      var badgeClass = "badge";
      if (o.status === "生产中") badgeClass += " warn";
      else if (o.status === "已完成") badgeClass += " done";
      return (
        "<tr>" +
          "<td>" + o.seq + "</td>" +
          "<td>" + o.projectNo + "</td>" +
          "<td>" + o.materialCode + "</td>" +
          "<td>" + o.materialName + "</td>" +
          "<td>" + o.orderNo + "</td>" +
          "<td>" + o.planQty + "</td>" +
          "<td>" + o.doneQty + "</td>" +
          "<td>" + o.planDate + "</td>" +
          "<td>" + o.workOrder + "</td>" +
          "<td>" + o.workCenter + "</td>" +
          '<td><span class="' + badgeClass + '">' + o.status + "</span></td>" +
        "</tr>"
      );
    }).join("");
  }

  function ringOption(value, color, max) {
    max = max || 100;
    return {
      series: [
        {
          type: "gauge",
          startAngle: 90,
          endAngle: -270,
          min: 0,
          max: max,
          radius: "88%",
          pointer: { show: false },
          progress: {
            show: true,
            overlap: false,
            roundCap: true,
            clip: false,
            itemStyle: {
              color: color,
              shadowBlur: 8,
              shadowColor: color
            }
          },
          axisLine: {
            lineStyle: {
              width: 8,
              color: [[1, "rgba(0,229,255,0.12)"]]
            }
          },
          splitLine: { show: false },
          axisTick: { show: false },
          axisLabel: { show: false },
          data: [{ value: value }],
          detail: {
            fontSize: 20,
            fontFamily: "Orbitron, sans-serif",
            color: color,
            formatter: "{value}",
            offsetCenter: [0, "8%"]
          },
          title: { show: false }
        }
      ]
    };
  }

  function initRingCharts() {
    var passEl = document.getElementById("chartPassRate");
    var defEl = document.getElementById("chartDefectRate");
    if (!passEl || !defEl || typeof echarts === "undefined") return;

    var passChart = echarts.init(passEl);
    passChart.setOption(ringOption(12, "#00e5ff", 20));
    charts.push(passChart);

    var defChart = echarts.init(defEl);
    defChart.setOption(ringOption(7, "#ff8a1a", 20));
    charts.push(defChart);
  }

  function initNcrChart() {
    var el = document.getElementById("chartNcr");
    if (!el || typeof echarts === "undefined") return;
    var chart = echarts.init(el);
    chart.setOption({
      grid: { left: 68, right: 24, top: 16, bottom: 24 },
      tooltip: {
        trigger: "axis",
        axisPointer: { type: "shadow" },
        backgroundColor: "rgba(8,16,28,0.92)",
        borderColor: "#00e5ff",
        textStyle: { color: "#e8f4ff", fontSize: 12 }
      },
      xAxis: {
        type: "value",
        splitLine: { lineStyle: { color: "rgba(0,229,255,0.08)" } },
        axisLabel: { color: "#8aa0b5", fontSize: 10 },
        axisLine: { show: false }
      },
      yAxis: {
        type: "category",
        data: ["2023-01", "2023-02", "2023-03", "2023-04", "2023-05", "2023-06", "2023-07"],
        axisLine: { lineStyle: { color: "rgba(0,229,255,0.3)" } },
        axisLabel: { color: "#8aa0b5", fontSize: 10 },
        axisTick: { show: false }
      },
      series: [
        {
          name: "NCR",
          type: "bar",
          barWidth: 10,
          data: [3, 5, 2, 4, 6, 3, 2],
          itemStyle: {
            color: new echarts.graphic.LinearGradient(0, 0, 1, 0, [
              { offset: 0, color: "rgba(0,229,255,0.15)" },
              { offset: 1, color: "#00e5ff" }
            ]),
            borderRadius: [0, 2, 2, 0]
          }
        }
      ]
    });
    charts.push(chart);
  }

  function initUphChart() {
    var el = document.getElementById("chartUph");
    if (!el || typeof echarts === "undefined") return;
    var chart = echarts.init(el);
    chart.setOption({
      series: [
        {
          type: "gauge",
          startAngle: 210,
          endAngle: -30,
          min: 0,
          max: 20000,
          radius: "100%",
          center: ["50%", "58%"],
          pointer: { show: false },
          progress: {
            show: true,
            width: 10,
            roundCap: true,
            itemStyle: {
              color: "#ff8a1a",
              shadowBlur: 10,
              shadowColor: "rgba(255,138,26,0.6)"
            }
          },
          axisLine: {
            lineStyle: {
              width: 10,
              color: [[1, "rgba(255,138,26,0.15)"]]
            }
          },
          splitLine: { show: false },
          axisTick: { show: false },
          axisLabel: { show: false },
          detail: { show: false },
          data: [{ value: 15000 }]
        }
      ]
    });
    charts.push(chart);
  }

  function initProjectsChart() {
    var el = document.getElementById("chartProjects");
    if (!el || typeof echarts === "undefined") return;
    var chart = echarts.init(el);
    var cats = ["电磁转子", "火电定子", "核电部件", "新能源", "检修项目", "技改项目"];
    var rate = [92, 78, 85, 96, 70, 88];
    var plan = [100, 100, 100, 100, 100, 100];
    chart.setOption({
      grid: { left: 48, right: 40, top: 36, bottom: 32 },
      legend: {
        top: 4,
        right: 8,
        textStyle: { color: "#8aa0b5", fontSize: 11 },
        itemWidth: 12,
        itemHeight: 8
      },
      tooltip: {
        trigger: "axis",
        backgroundColor: "rgba(8,16,28,0.92)",
        borderColor: "#00e5ff",
        textStyle: { color: "#e8f4ff", fontSize: 12 }
      },
      xAxis: {
        type: "category",
        data: cats,
        axisLine: { lineStyle: { color: "rgba(0,229,255,0.3)" } },
        axisLabel: { color: "#8aa0b5", fontSize: 10 },
        axisTick: { show: false }
      },
      yAxis: [
        {
          type: "value",
          name: "%",
          max: 100,
          nameTextStyle: { color: "#8aa0b5", fontSize: 10 },
          splitLine: { lineStyle: { color: "rgba(0,229,255,0.08)" } },
          axisLabel: { color: "#8aa0b5", fontSize: 10 }
        }
      ],
      series: [
        {
          name: "完成率",
          type: "bar",
          barWidth: 16,
          data: rate,
          itemStyle: {
            color: new echarts.graphic.LinearGradient(0, 0, 0, 1, [
              { offset: 0, color: "#00e5ff" },
              { offset: 1, color: "rgba(0,120,160,0.3)" }
            ]),
            borderRadius: [2, 2, 0, 0]
          }
        },
        {
          name: "目标",
          type: "line",
          data: plan,
          symbol: "circle",
          symbolSize: 6,
          lineStyle: { color: "#ff8a1a", width: 2 },
          itemStyle: { color: "#ff8a1a" }
        }
      ]
    });
    charts.push(chart);
  }

  function initOutputChart() {
    var el = document.getElementById("chartOutput");
    if (!el || typeof echarts === "undefined") return;
    var chart = echarts.init(el);
    chart.setOption({
      grid: { left: 42, right: 16, top: 36, bottom: 32 },
      legend: {
        top: 4,
        right: 8,
        textStyle: { color: "#8aa0b5", fontSize: 11 },
        itemWidth: 12,
        itemHeight: 8
      },
      tooltip: {
        trigger: "axis",
        backgroundColor: "rgba(8,16,28,0.92)",
        borderColor: "#00e5ff",
        textStyle: { color: "#e8f4ff", fontSize: 12 }
      },
      xAxis: {
        type: "category",
        data: ["冲片", "线圈", "铁心", "机座", "转子"],
        axisLine: { lineStyle: { color: "rgba(0,229,255,0.3)" } },
        axisLabel: { color: "#8aa0b5", fontSize: 10 },
        axisTick: { show: false }
      },
      yAxis: {
        type: "value",
        splitLine: { lineStyle: { color: "rgba(0,229,255,0.08)" } },
        axisLabel: { color: "#8aa0b5", fontSize: 10 }
      },
      series: [
        {
          name: "计划",
          type: "bar",
          barGap: "20%",
          barWidth: 12,
          data: [320, 280, 150, 90, 60],
          itemStyle: {
            color: "rgba(0,229,255,0.35)",
            borderRadius: [2, 2, 0, 0]
          }
        },
        {
          name: "实际",
          type: "bar",
          barWidth: 12,
          data: [298, 265, 142, 86, 58],
          itemStyle: {
            color: new echarts.graphic.LinearGradient(0, 0, 0, 1, [
              { offset: 0, color: "#2ee59d" },
              { offset: 1, color: "rgba(46,229,157,0.2)" }
            ]),
            borderRadius: [2, 2, 0, 0]
          }
        }
      ]
    });
    charts.push(chart);
  }

  function resizeCharts() {
    charts.forEach(function (c) {
      try { c.resize(); } catch (e) { /* ignore */ }
    });
  }

  function initAll() {
    bindNav();
    renderFlow();
    renderOrders();
    updateClock();
    setInterval(updateClock, 1000);

    initRingCharts();
    initNcrChart();
    initUphChart();
    initProjectsChart();
    initOutputChart();

    window.addEventListener("resize", function () {
      resizeCharts();
    });
  }

  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", initAll);
  } else {
    initAll();
  }
})();

/**
 * National Supercomputing Xi'an Center — digital twin dashboard charts
 */
(function () {
  "use strict";

  var THEME = {
    cyan: "#00d4ff",
    orange: "#ff9a2e",
    red: "#ff4d4f",
    yellow: "#f5d76e",
    teal: "#14e0c0",
    green: "#3dff9a",
    text: "rgba(200, 230, 255, 0.92)",
    textDim: "rgba(140, 180, 210, 0.75)",
    axis: "rgba(0, 212, 255, 0.35)",
    split: "rgba(0, 80, 120, 0.35)",
    track: "rgba(0, 40, 70, 0.65)",
    bg: "#020b18"
  };

  var charts = [];

  function initChart(id) {
    var el = document.getElementById(id);
    if (!el || typeof echarts === "undefined") return null;
    var c = echarts.init(el, null, { renderer: "canvas" });
    charts.push(c);
    return c;
  }

  function darkTooltip(extra) {
    var t = {
      backgroundColor: "rgba(2, 12, 28, 0.92)",
      borderColor: "rgba(0, 212, 255, 0.45)",
      borderWidth: 1,
      textStyle: { color: THEME.text, fontSize: 12 },
      extraCssText: "box-shadow:0 0 16px rgba(0,212,255,0.25);"
    };
    if (extra) {
      for (var k in extra) {
        if (Object.prototype.hasOwnProperty.call(extra, k)) t[k] = extra[k];
      }
    }
    return t;
  }

  function axisCommon() {
    return {
      axisLine: { lineStyle: { color: THEME.axis } },
      axisTick: { show: false },
      axisLabel: { color: THEME.textDim, fontSize: 10 },
      splitLine: { lineStyle: { color: THEME.split, type: "dashed" } }
    };
  }

  function makeAreaColor(hex, a0, a1) {
    a0 = a0 == null ? 0.45 : a0;
    a1 = a1 == null ? 0.02 : a1;
    function hexToRgba(h, a) {
      var n = h.replace("#", "");
      var r = parseInt(n.slice(0, 2), 16);
      var g = parseInt(n.slice(2, 4), 16);
      var b = parseInt(n.slice(4, 6), 16);
      return "rgba(" + r + "," + g + "," + b + "," + a + ")";
    }
    return new echarts.graphic.LinearGradient(0, 0, 0, 1, [
      { offset: 0, color: hexToRgba(hex, a0) },
      { offset: 1, color: hexToRgba(hex, a1) }
    ]);
  }

  function pad2(n) {
    return n < 10 ? "0" + n : String(n);
  }

  var WEEKDAYS = ["\u65e5", "\u4e00", "\u4e8c", "\u4e09", "\u56db", "\u4e94", "\u516d"];

  function updateClock() {
    var el = document.getElementById("liveClock");
    if (!el) return;
    var d = new Date();
    var y = d.getFullYear();
    var m = pad2(d.getMonth() + 1);
    var day = pad2(d.getDate());
    var w = WEEKDAYS[d.getDay()];
    var hh = pad2(d.getHours());
    var mm = pad2(d.getMinutes());
    el.textContent = y + "." + m + "." + day + " \u661f\u671f" + w + " " + hh + ":" + mm;
  }

  var monthsShort = ["2\u6708", "3\u6708", "4\u6708", "5\u6708", "6\u6708", "7\u6708", "8\u6708", "9\u6708", "10\u6708", "11\u6708", "12\u6708"];
  var months12 = ["1\u6708", "2\u6708", "3\u6708", "4\u6708", "5\u6708", "6\u6708", "7\u6708", "8\u6708", "9\u6708", "10\u6708", "11\u6708", "12\u6708"];
  var hours24 = [];
  for (var h = 0; h < 24; h++) hours24.push(pad2(h) + ":00");

  function optionLineHist(color, data) {
    return {
      tooltip: darkTooltip({ trigger: "axis" }),
      grid: { left: 28, right: 8, top: 12, bottom: 22 },
      xAxis: Object.assign(
        { type: "category", data: monthsShort, boundaryGap: false },
        axisCommon(),
        { splitLine: { show: false } }
      ),
      yAxis: Object.assign({ type: "value", splitNumber: 3 }, axisCommon()),
      series: [{
        type: "line",
        smooth: true,
        showSymbol: false,
        data: data,
        lineStyle: { width: 2.5, color: color, shadowBlur: 12, shadowColor: color },
        itemStyle: { color: color },
        areaStyle: { color: makeAreaColor(color, 0.4, 0.02) }
      }]
    };
  }

  function optionSemiGauge(value, max, min, title, colorStops, pointerColor, detailColor) {
    return {
      series: [{
        type: "gauge",
        startAngle: 180,
        endAngle: 0,
        min: min,
        max: max,
        center: ["50%", "68%"],
        radius: "108%",
        axisLine: {
          lineStyle: {
            width: 14,
            color: colorStops,
            shadowBlur: 18,
            shadowColor: "rgba(0, 212, 255, 0.35)"
          }
        },
        progress: {
          show: true,
          width: 14,
          roundCap: true,
          itemStyle: { color: pointerColor, shadowBlur: 16, shadowColor: pointerColor }
        },
        pointer: {
          length: "58%",
          width: 4,
          itemStyle: { color: pointerColor, shadowBlur: 10, shadowColor: pointerColor }
        },
        anchor: { show: true, showAbove: true, size: 8, itemStyle: { color: pointerColor } },
        axisTick: { show: false },
        splitLine: { show: false },
        axisLabel: { show: false },
        title: { show: true, offsetCenter: [0, "28%"], color: THEME.textDim, fontSize: 11 },
        detail: {
          valueAnimation: true,
          offsetCenter: [0, "-8%"],
          formatter: function (v) { return v.toFixed(2); },
          color: detailColor,
          fontSize: 22,
          fontFamily: "Orbitron, sans-serif",
          fontWeight: 700,
          textShadowColor: detailColor,
          textShadowBlur: 12
        },
        data: [{ value: value, name: title }]
      }]
    };
  }

  function optionTempGauge(value, max, color, name) {
    return {
      series: [{
        type: "gauge",
        startAngle: 90,
        endAngle: -270,
        min: 0,
        max: max,
        radius: "88%",
        center: ["50%", "50%"],
        pointer: { show: false },
        axisLine: { lineStyle: { width: 8, color: [[1, THEME.track]] } },
        progress: {
          show: true,
          roundCap: true,
          width: 8,
          itemStyle: { color: color, shadowBlur: 14, shadowColor: color }
        },
        axisTick: { show: false },
        splitLine: { show: false },
        axisLabel: { show: false },
        title: { show: true, offsetCenter: [0, "42%"], color: THEME.textDim, fontSize: 11 },
        detail: {
          valueAnimation: true,
          offsetCenter: [0, "-6%"],
          formatter: "{value}\u2103",
          color: color,
          fontSize: 16,
          fontFamily: "Orbitron, sans-serif",
          fontWeight: 700,
          textShadowColor: color,
          textShadowBlur: 10
        },
        data: [{ value: value, name: name }]
      }]
    };
  }

  function optionRingGauge(value, max, color, name) {
    return {
      series: [{
        type: "gauge",
        startAngle: 90,
        endAngle: -270,
        min: 0,
        max: max,
        radius: "78%",
        center: ["50%", "46%"],
        pointer: { show: false },
        axisLine: { lineStyle: { width: 10, color: [[1, THEME.track]] } },
        progress: {
          show: true,
          roundCap: true,
          width: 10,
          itemStyle: { color: color, shadowBlur: 12, shadowColor: color }
        },
        axisTick: { show: false },
        splitLine: { show: false },
        axisLabel: { show: false },
        title: { show: true, offsetCenter: [0, "78%"], color: THEME.textDim, fontSize: 12 },
        detail: {
          valueAnimation: true,
          offsetCenter: [0, "0%"],
          formatter: "{value}",
          color: "#fff",
          fontSize: 20,
          fontFamily: "Orbitron, sans-serif",
          fontWeight: 700,
          textShadowColor: color,
          textShadowBlur: 12
        },
        data: [{ value: value, name: name }]
      }]
    };
  }

  function optionSecDonut(online, offline) {
    var rate = Math.round((online / (online + offline)) * 100);
    return {
      title: {
        text: rate + "%",
        left: "center",
        top: "center",
        textStyle: {
          color: THEME.green,
          fontSize: 14,
          fontFamily: "Orbitron, sans-serif",
          fontWeight: 700,
          textShadowColor: THEME.green,
          textShadowBlur: 8
        }
      },
      tooltip: darkTooltip({ trigger: "item" }),
      series: [{
        type: "pie",
        radius: ["55%", "78%"],
        center: ["50%", "50%"],
        label: { show: false },
        labelLine: { show: false },
        data: [
          {
            value: online,
            name: "\u5728\u7ebf",
            itemStyle: {
              color: THEME.green,
              shadowBlur: 12,
              shadowColor: THEME.green,
              borderWidth: 2,
              borderColor: THEME.bg
            }
          },
          {
            value: offline,
            name: "\u79bb\u7ebf",
            itemStyle: {
              color: THEME.red,
              shadowBlur: 8,
              shadowColor: THEME.red,
              borderWidth: 2,
              borderColor: THEME.bg
            }
          }
        ]
      }]
    };
  }

  function optionGlowBars(data, gradientTop, pictorialColor) {
    return {
      tooltip: darkTooltip({ trigger: "axis" }),
      grid: { left: 36, right: 12, top: 18, bottom: 28 },
      xAxis: Object.assign(
        {
          type: "category",
          data: months12,
          axisLabel: { color: THEME.textDim, fontSize: 10, interval: 0 }
        },
        axisCommon(),
        { splitLine: { show: false } }
      ),
      yAxis: Object.assign({ type: "value", splitNumber: 4 }, axisCommon()),
      series: [
        {
          type: "bar",
          barWidth: 12,
          data: data,
          itemStyle: {
            color: new echarts.graphic.LinearGradient(0, 0, 0, 1, [
              { offset: 0, color: gradientTop },
              { offset: 1, color: "rgba(0, 212, 255, 0)" }
            ]),
            shadowBlur: 10,
            shadowColor: gradientTop
          }
        },
        {
          type: "pictorialBar",
          symbol: "rect",
          symbolSize: [12, 3],
          symbolOffset: [0, -2],
          symbolPosition: "end",
          data: data,
          itemStyle: {
            color: pictorialColor || "#fff",
            shadowBlur: 8,
            shadowColor: THEME.cyan
          },
          z: 12
        }
      ]
    };
  }

  function buildAll() {
    var c;

    c = initChart("chartElecHist");
    if (c) {
      c.setOption(optionLineHist(THEME.orange, [220, 260, 240, 310, 280, 350, 320, 380, 360, 400, 390]));
    }

    c = initChart("chartWaterHist");
    if (c) {
      c.setOption(optionLineHist(THEME.cyan, [180, 200, 190, 230, 210, 250, 240, 270, 260, 290, 280]));
    }

    c = initChart("chartPUE");
    if (c) {
      c.setOption(optionSemiGauge(
        1.41, 2.0, 1.0, "\u56ed\u533aPUE",
        [[0.35, THEME.green], [0.55, THEME.yellow], [0.75, THEME.orange], [1, THEME.red]],
        "#c8ff6a", "#c8ff6a"
      ));
    }

    c = initChart("chartCUE");
    if (c) {
      c.setOption(optionSemiGauge(
        0.62, 1.2, 0, "\u56ed\u533aCUE",
        [[0.35, THEME.cyan], [0.55, THEME.teal], [0.75, THEME.yellow], [1, THEME.orange]],
        THEME.cyan, THEME.cyan
      ));
    }

    c = initChart("chartPueRank");
    if (c) {
      c.setOption({
        tooltip: darkTooltip({ trigger: "axis", axisPointer: { type: "shadow" } }),
        grid: { left: 78, right: 40, top: 8, bottom: 8 },
        xAxis: Object.assign({ type: "value", max: 2, splitNumber: 4 }, axisCommon()),
        yAxis: {
          type: "category",
          data: ["\u673a\u623f NO.3", "\u673a\u623f NO.2", "\u673a\u623f NO.1"],
          axisLine: { show: false },
          axisTick: { show: false },
          axisLabel: {
            color: THEME.cyan,
            fontSize: 11,
            fontFamily: "Orbitron, Noto Sans SC, sans-serif"
          }
        },
        series: [{
          type: "bar",
          barWidth: 10,
          data: [1.1, 1.5, 1.8],
          label: {
            show: true,
            position: "right",
            color: "#fff",
            fontFamily: "Orbitron, sans-serif",
            fontSize: 12,
            formatter: "{c}"
          },
          itemStyle: {
            color: new echarts.graphic.LinearGradient(1, 0, 0, 0, [
              { offset: 0, color: "#7afcff" },
              { offset: 0.5, color: THEME.cyan },
              { offset: 1, color: "rgba(0, 80, 140, 0.35)" }
            ]),
            shadowBlur: 14,
            shadowColor: THEME.cyan,
            borderRadius: [0, 2, 2, 0]
          }
        }]
      });
    }

    c = initChart("chartTemp1");
    if (c) c.setOption(optionTempGauge(37, 50, THEME.red, "\u673a\u623f1"));
    c = initChart("chartTemp2");
    if (c) c.setOption(optionTempGauge(30, 50, THEME.orange, "\u673a\u623f2"));
    c = initChart("chartTemp3");
    if (c) c.setOption(optionTempGauge(25, 50, THEME.yellow, "\u673a\u623f3"));

    c = initChart("chartTempHum");
    if (c) {
      var tempData = [];
      var humData = [];
      for (var i = 0; i < 24; i++) {
        tempData.push(22 + Math.round(8 * Math.sin((i / 24) * Math.PI * 2) + (i % 3)));
        humData.push(45 + Math.round(18 * Math.cos((i / 24) * Math.PI * 2) + (i % 4)));
      }
      c.setOption({
        tooltip: darkTooltip({ trigger: "axis" }),
        legend: {
          top: 0,
          right: 4,
          textStyle: { color: THEME.textDim, fontSize: 10 },
          itemWidth: 12,
          itemHeight: 6
        },
        grid: { left: 36, right: 36, top: 24, bottom: 22 },
        xAxis: Object.assign(
          {
            type: "category",
            data: hours24,
            boundaryGap: false,
            axisLabel: { color: THEME.textDim, fontSize: 9, interval: 3 }
          },
          axisCommon(),
          { splitLine: { show: false } }
        ),
        yAxis: [
          Object.assign({
            type: "value",
            name: "\u2103",
            nameTextStyle: { color: THEME.textDim, fontSize: 9 },
            splitNumber: 3
          }, axisCommon()),
          Object.assign({
            type: "value",
            name: "%",
            nameTextStyle: { color: THEME.textDim, fontSize: 9 },
            splitNumber: 3,
            splitLine: { show: false }
          }, axisCommon())
        ],
        series: [
          {
            name: "\u6e29\u5ea6",
            type: "line",
            smooth: true,
            showSymbol: false,
            yAxisIndex: 0,
            data: tempData,
            lineStyle: { width: 2, color: "#1a6dff", shadowBlur: 10, shadowColor: "#1a6dff" },
            itemStyle: { color: "#1a6dff" },
            areaStyle: { color: "rgba(26,109,255,0.45)" }
          },
          {
            name: "\u6e7f\u5ea6",
            type: "line",
            smooth: true,
            showSymbol: false,
            yAxisIndex: 1,
            data: humData,
            lineStyle: { width: 2, color: THEME.cyan, shadowBlur: 10, shadowColor: THEME.cyan },
            itemStyle: { color: THEME.cyan },
            areaStyle: { color: "rgba(0,212,255,0.35)" }
          }
        ]
      });
    }

    c = initChart("chartPowerDonut");
    if (c) {
      c.setOption({
        title: {
          text: "\u603b\u529f\u8017",
          subtext: "1024 KW",
          left: "center",
          top: "38%",
          textStyle: { color: THEME.textDim, fontSize: 11, fontWeight: 400 },
          subtextStyle: {
            color: THEME.cyan,
            fontSize: 13,
            fontFamily: "Orbitron, sans-serif",
            fontWeight: 700
          }
        },
        tooltip: darkTooltip({ trigger: "item" }),
        series: [{
          type: "pie",
          radius: ["58%", "78%"],
          center: ["50%", "50%"],
          label: { show: false },
          labelLine: { show: false },
          data: [
            {
              value: 637.4,
              name: "IT",
              itemStyle: {
                color: THEME.cyan, shadowBlur: 15, shadowColor: THEME.cyan,
                borderWidth: 2, borderColor: THEME.bg
              }
            },
            {
              value: 153.5,
              name: "\u7a7a\u8c03",
              itemStyle: {
                color: THEME.orange, shadowBlur: 15, shadowColor: THEME.orange,
                borderWidth: 2, borderColor: THEME.bg
              }
            },
            {
              value: 26.7,
              name: "\u7167\u660e",
              itemStyle: {
                color: THEME.yellow, shadowBlur: 15, shadowColor: THEME.yellow,
                borderWidth: 2, borderColor: THEME.bg
              }
            },
            {
              value: 11.8,
              name: "\u5176\u4ed6",
              itemStyle: {
                color: THEME.teal, shadowBlur: 15, shadowColor: THEME.teal,
                borderWidth: 2, borderColor: THEME.bg
              }
            }
          ]
        }]
      });
    }

    c = initChart("chartSecCam");
    if (c) c.setOption(optionSecDonut(480, 120));
    c = initChart("chartSecDoor");
    if (c) c.setOption(optionSecDonut(480, 120));

    var alarmData = [42, 55, 38, 70, 62, 88, 76, 95, 68, 80, 72, 90];
    c = initChart("chartAlarmYear");
    if (c) c.setOption(optionGlowBars(alarmData, "#7afcff", "#fff"));

    c = initChart("chartFatal");
    if (c) c.setOption(optionRingGauge(105, 120, THEME.red, "\u81f4\u547d"));
    c = initChart("chartSerious");
    if (c) c.setOption(optionRingGauge(93, 120, THEME.orange, "\u4e25\u91cd"));
    c = initChart("chartGeneral");
    if (c) c.setOption(optionRingGauge(105, 120, THEME.yellow, "\u4e00\u822c"));
    c = initChart("chartNotice");
    if (c) c.setOption(optionRingGauge(105, 120, THEME.cyan, "\u901a\u77e5"));

    var repairData = [120, 98, 140, 110, 160, 130, 175, 150, 145, 168, 155, 180];
    c = initChart("chartRepairHours");
    if (c) {
      c.setOption({
        tooltip: darkTooltip({ trigger: "axis" }),
        grid: { left: 36, right: 12, top: 18, bottom: 28 },
        xAxis: Object.assign(
          {
            type: "category",
            data: months12,
            axisLabel: { color: THEME.textDim, fontSize: 10, interval: 0 }
          },
          axisCommon(),
          { splitLine: { show: false } }
        ),
        yAxis: Object.assign({ type: "value", splitNumber: 4 }, axisCommon()),
        series: [
          {
            type: "bar",
            barWidth: 12,
            data: repairData,
            itemStyle: {
              color: new echarts.graphic.LinearGradient(0, 0, 0, 1, [
                { offset: 0, color: "#ffe08a" },
                { offset: 0.45, color: THEME.orange },
                { offset: 1, color: "rgba(255, 154, 46, 0)" }
              ]),
              shadowBlur: 10,
              shadowColor: THEME.orange
            }
          },
          {
            type: "pictorialBar",
            symbol: "rect",
            symbolSize: [12, 3],
            symbolOffset: [0, -2],
            symbolPosition: "end",
            data: repairData,
            itemStyle: {
              color: "#fff6c8",
              shadowBlur: 8,
              shadowColor: THEME.yellow
            },
            z: 12
          }
        ]
      });
    }
  }

  function initAll() {
    buildAll();
    updateClock();
    setInterval(updateClock, 1000);

    var resizeTimer = null;
    window.addEventListener("resize", function () {
      if (resizeTimer) clearTimeout(resizeTimer);
      resizeTimer = setTimeout(function () {
        for (var i = 0; i < charts.length; i++) {
          try { charts[i].resize(); } catch (e) {}
        }
      }, 120);
    });
  }

  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", initAll);
  } else {
    initAll();
  }
})();